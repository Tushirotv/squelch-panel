#include "infolive.hpp"
#include <QDateTime>
#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include "conexao.hpp"

static QJsonObject objeto(const QByteArray &corpo)
{
	return QJsonDocument::fromJson(corpo).object();
}

static QByteArray json(const QJsonObject &o)
{
	return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

Resultado explicar(int codigo, const QByteArray &corpo)
{
	if (codigo == 0)
		return {false, "Info.SemConexao", QString()};
	if (codigo == 401)
		return {false, "Info.Autorizar", QString()};
	const QJsonObject o = objeto(corpo), e = o.value("error").toObject();
	const QString motivo = e.value("errors").toArray().first().toObject().value("reason").toString();
	QString texto = e.isEmpty() ? o.value("message").toString() : e.value("message").toString();
	texto = QString("%1 %2 %3").arg(codigo).arg(motivo, texto.left(200)).simplified();
	if (motivo == "quotaExceeded" || motivo == "dailyLimitExceeded")
		return {false, "Info.Cota", texto};
	if (motivo == "liveStreamingNotEnabled")
		return {false, "Info.LiveDesativada", texto};
	return {false, "Info.Recusou", texto};
}

void procurarCategorias(Conta &c, const QString &texto, std::function<void(int, const QList<Categoria> &)> fim)
{
	const QString t = texto.simplified();
	const bool twitch = c.plataforma == Plataforma::Twitch;
	const QString url = twitch ? enderecos().twitchApi + "/search/categories?" + formulario({{"query", t}, {"first", "20"}})
				   : enderecos().kickApi + "/v2/categories?" + formulario({{"name", t}, {"limit", "25"}});
	c.chamar("GET", url, [fim](int codigo, const QByteArray &corpo) {
		QList<Categoria> lista;
		for (const QJsonValue &v : objeto(corpo).value("data").toArray()) {
			const QJsonObject o = v.toObject();
			const QJsonValue id = o.value("id");
			QString capa = o.value(o.contains("box_art_url") ? "box_art_url" : "thumbnail").toString();
			capa.replace("-52x72.", "-104x144."); // a Twitch faz a imagem no tamanho pedido no endereco
			lista.append({id.isString() ? id.toString() : QString::number(id.toInteger()), o.value("name").toString(), QUrl(capa)});
		}
		fim(codigo, lista);
	});
}

static const Categoria *exata(const QList<Categoria> &lista, const QString &nome)
{
	for (const Categoria &k : lista)
		if (k.nome.simplified().compare(nome.simplified(), Qt::CaseInsensitive) == 0)
			return &k;
	return nullptr;
}

void conferirCategoria(Conta &c, const QString &nome, std::function<void(int, const Categoria &, const QList<Categoria> &)> fim)
{
	Conta *conta = &c;
	procurarCategorias(c, nome, [conta, nome, fim](int codigo, const QList<Categoria> &lista) {
		if (const Categoria *k = codigo == 200 ? exata(lista, nome) : nullptr) {
			fim(codigo, *k, {});
			return;
		}
		// Nada parecido com o nome inteiro: tenta so a maior palavra dele
		static const QRegularExpression separa("\\W+", QRegularExpression::UseUnicodePropertiesOption);
		QString maior;
		for (const QString &p : nome.split(separa, Qt::SkipEmptyParts))
			if (p.size() > maior.size())
				maior = p;
		if (codigo != 200 || !lista.isEmpty() || maior.size() < 3 || maior == nome) {
			fim(codigo, Categoria(), lista);
			return;
		}
		procurarCategorias(*conta, maior, [fim](int outro, const QList<Categoria> &parecidas) { fim(outro, Categoria(), parecidas); });
	});
}

void contarPublico(Conta &c, const QString &id, std::function<void(qint64, bool)> fim)
{
	const bool twitch = c.plataforma == Plataforma::Twitch;
	const int limite = twitch ? 100 : 1000; // o maximo de cada uma; a Twitch manda as maiores primeiro
	const QString url = twitch ? enderecos().twitchApi + "/streams?" + formulario({{"game_id", id}, {"first", QString::number(limite)}})
				   : enderecos().kickApi + "/v2/livestreams?" + formulario({{"category_id", id}, {"limit", QString::number(limite)}});
	c.chamar("GET", url, [fim, limite](int codigo, const QByteArray &corpo) {
		if (codigo != 200) {
			fim(-1, false);
			return;
		}
		const QJsonArray lives = objeto(corpo).value("data").toArray();
		qint64 total = 0;
		for (const QJsonValue &v : lives)
			total += qMax<qint64>(0, v.toObject().value("viewer_count").toInteger());
		fim(total, lives.size() >= limite);
	});
}

void baixarCapa(QObject *dono, const QUrl &url, std::function<void(const QImage &)> fim)
{
	if (url.scheme() != QUrl(enderecos().twitchApi).scheme()) { // so conexao segura; nos testes, a do servidor local
		fim(QImage());
		return;
	}
	auto *c = new Conexao(dono);
	QObject::connect(c, &Conexao::respondeu, dono, [c, fim](int codigo, QByteArray d) {
		c->deleteLater();
		QBuffer memoria(&d);
		QImageReader leitor(&memoria);
		leitor.setDecideFormatFromContent(true);
		const QSize t = leitor.size();
		const QByteArray formato = leitor.format();
		const bool boa = codigo == 200 && (formato == "png" || formato == "jpeg" || formato == "webp") && t.isValid() && t.width() <= 4000 && t.height() <= 4000;
		fim(boa ? leitor.read() : QImage());
	});
	QObject::connect(c, &Conexao::caiu, dono, [c, fim](const QString &) {
		c->deleteLater();
		fim(QImage());
	});
	c->pedir(url);
}

QString categoriaYouTube(const ConfigInfo &i)
{
	if (!i.categoriaYouTube.isEmpty())
		return i.categoriaYouTube;
	return i.categoria.compare("Just Chatting", Qt::CaseInsensitive) == 0 ? "22" : "20"; // pessoas e blogs; jogos
}

void lerTwitch(Conta &c, std::function<void(const QString &, const QString &)> fim)
{
	c.chamar("GET", enderecos().twitchApi + "/channels?" + formulario({{"broadcaster_id", c.config().id}}), [fim](int codigo, const QByteArray &corpo) {
		const QJsonObject o = objeto(corpo).value("data").toArray().first().toObject();
		if (codigo == 200)
			fim(o.value("title").toString(), o.value("game_name").toString());
	});
}

// Acha a categoria pelo nome exato. Sem ela, o titulo ainda e trocado e o painel avisa.
static void comCategoria(Conta &c, const QString &nome, std::function<void(const QString &id, const Resultado &)> f)
{
	if (nome.trimmed().isEmpty()) {
		f(QString(), {true, QString(), QString()});
		return;
	}
	procurarCategorias(c, nome, [nome, f](int codigo, const QList<Categoria> &lista) {
		if (codigo != 200) {
			f(QString(), explicar(codigo, QByteArray()));
			return;
		}
		if (const Categoria *k = exata(lista, nome))
			f(k->id, {true, QString(), QString()});
		else
			f(QString(), {false, "Info.SemCategoria", nome});
	});
}

static void aplicarSimples(Conta &c, const ConfigInfo &i, Fim fim)
{
	Conta *conta = &c;
	comCategoria(c, i.categoria, [conta, i, fim](const QString &id, const Resultado &categoria) {
		if (categoria.chave == "Info.SemConexao" || categoria.chave == "Info.Autorizar") {
			fim(categoria);
			return;
		}
		const bool twitch = conta->plataforma == Plataforma::Twitch;
		QJsonObject o{{twitch ? "title" : "stream_title", i.titulo}};
		if (!id.isEmpty())
			o.insert(twitch ? "game_id" : "category_id", twitch ? QJsonValue(id) : QJsonValue(id.toLongLong()));
		const QString url = twitch ? enderecos().twitchApi + "/channels?" + formulario({{"broadcaster_id", conta->config().id}})
					   : enderecos().kickApi + "/v1/channels";
		conta->chamar("PATCH", url, [fim, categoria](int codigo, const QByteArray &corpo) {
			if (codigo != 204 && codigo != 200)
				fim(explicar(codigo, corpo));
			else
				fim(categoria.ok ? Resultado{true, "Info.Aplicada", QString()} : categoria);
		}, json(o));
	});
}

void aplicarTwitch(Conta &c, const ConfigInfo &i, Fim fim)
{
	aplicarSimples(c, i, std::move(fim));
}

void aplicarKick(Conta &c, const ConfigInfo &i, Fim fim)
{
	ConfigInfo la = i;
	la.categoria = i.naKick(i.categoria);
	aplicarSimples(c, la, std::move(fim));
}

// YouTube: mexe na live que esta no ar ou, se nao houver, na que esta chave vai por no ar; se nenhuma existir, cria.
namespace {
struct Trabalho : std::enable_shared_from_this<Trabalho> {
	Conta *conta = nullptr;
	ConfigInfo info;
	QString chave, transmissao, live;
	std::shared_ptr<QString> capa;
	bool criada = false;
	Fim fim;

	void chamar(const QByteArray &metodo, const QString &recurso, const QList<QPair<QByteArray, QString>> &campos,
		    std::function<void(Trabalho &, const QJsonObject &)> certo, const QJsonObject &corpo = QJsonObject())
	{
		conta->chamar(metodo, enderecos().youtubeApi + recurso + "?" + formulario(campos),
			      [eu = shared_from_this(), certo](int codigo, const QByteArray &d) {
				      if (codigo == 200)
					      certo(*eu, objeto(d));
				      else
					      eu->fim(explicar(codigo, d));
			      },
			      corpo.isEmpty() ? QByteArray() : json(corpo));
	}

	QString titulo() const { return QString(info.titulo).remove('<').remove('>').left(100); }
	QString descricao() const { return QString(info.descricao).remove('<').remove('>'); }
	QString categoria() const { return categoriaYouTube(info); }

	void comecar()
	{
		chamar("GET", "/liveBroadcasts", {{"part", "id"}, {"broadcastStatus", "active"}}, [](Trabalho &t, const QJsonObject &o) {
			t.live = o.value("items").toArray().first().toObject().value("id").toString();
			if (t.live.isEmpty())
				t.acharTransmissao();
			else
				t.lerVideo();
		});
	}

	void acharTransmissao()
	{
		chamar("GET", "/liveStreams", {{"part", "id,cdn"}, {"mine", "true"}, {"maxResults", "50"}}, [](Trabalho &t, const QJsonObject &o) {
			for (const QJsonValue &v : o.value("items").toArray()) {
				const QJsonObject s = v.toObject();
				if (!t.chave.isEmpty() && s.value("cdn").toObject().value("ingestionInfo").toObject().value("streamName").toString() == t.chave)
					t.transmissao = s.value("id").toString();
			}
			if (t.transmissao.isEmpty())
				t.fim({false, "Info.SemChaveYouTube", QString()});
			else
				t.acharPreparada();
		});
	}

	void acharPreparada()
	{
		chamar("GET", "/liveBroadcasts", {{"part", "id,snippet,contentDetails"}, {"broadcastStatus", "upcoming"}, {"maxResults", "50"}},
		       [](Trabalho &t, const QJsonObject &o) {
			       const QDateTime agora = QDateTime::currentDateTimeUtc();
			       qint64 menor = 0;
			       for (const QJsonValue &v : o.value("items").toArray()) {
				       const QJsonObject b = v.toObject(), d = b.value("contentDetails").toObject();
				       if (d.value("boundStreamId").toString() != t.transmissao)
					       continue;
				       // A que comeca sozinha vem antes; depois, a de horario mais perto de agora
				       const QDateTime hora = QDateTime::fromString(b.value("snippet").toObject().value("scheduledStartTime").toString(), Qt::ISODate);
				       qint64 longe = hora.isValid() ? qAbs(agora.secsTo(hora)) + 1 : 4000000000LL;
				       if (!d.value("enableAutoStart").toBool())
					       longe += 8000000000LL;
				       if (t.live.isEmpty() || longe < menor) {
					       menor = longe;
					       t.live = b.value("id").toString();
				       }
			       }
			       if (t.live.isEmpty())
				       t.criar();
			       else
				       t.lerVideo();
		       });
	}

	void criar()
	{
		const QJsonObject corpo{
			{"snippet", QJsonObject{{"title", titulo()}, {"description", descricao()}, {"categoryId", categoria()},
						{"scheduledStartTime", QDateTime::currentDateTimeUtc().addSecs(60).toString(Qt::ISODate)}}},
			{"status", QJsonObject{{"privacyStatus", info.privacidade.isEmpty() ? "private" : info.privacidade}, {"selfDeclaredMadeForKids", false}}},
			{"contentDetails", QJsonObject{{"enableAutoStart", true}, {"enableAutoStop", true}}}};
		chamar("POST", "/liveBroadcasts", {{"part", "id,snippet,status,contentDetails"}}, [](Trabalho &t, const QJsonObject &o) {
			t.live = o.value("id").toString();
			t.criada = true;
			t.chamar("POST", "/liveBroadcasts/bind", {{"id", t.live}, {"part", "id"}, {"streamId", t.transmissao}},
				 [](Trabalho &t2, const QJsonObject &) { t2.enviarCapa(); });
		}, corpo);
	}

	// Ao gravar, o YouTube apaga o que nao for enviado junto: le tudo e devolve com as mudancas
	void lerVideo()
	{
		chamar("GET", "/videos", {{"part", "snippet,status"}, {"id", live}}, [](Trabalho &t, const QJsonObject &o) {
			const QJsonObject video = o.value("items").toArray().first().toObject();
			if (video.isEmpty()) {
				t.fim({false, "Info.Recusou", "video"});
				return;
			}
			auto copiar = [](const QJsonObject &de, std::initializer_list<const char *> campos) {
				QJsonObject r;
				for (const char *c : campos)
					if (de.contains(c))
						r.insert(c, de.value(c));
				return r;
			};
			QJsonObject s = copiar(video.value("snippet").toObject(), {"title", "description", "tags", "categoryId", "defaultLanguage", "defaultAudioLanguage"});
			s.insert("title", t.titulo());
			if (!t.info.descricao.trimmed().isEmpty())
				s.insert("description", t.descricao());
			if (!t.info.categoria.trimmed().isEmpty() || !t.info.categoriaYouTube.isEmpty())
				s.insert("categoryId", t.categoria());
			QJsonObject corpo{{"id", t.live}, {"snippet", s}};
			QString partes = "snippet";
			const QJsonObject antes = video.value("status").toObject();
			if (!t.info.privacidade.isEmpty() && antes.value("privacyStatus").toString() != t.info.privacidade) {
				QJsonObject e = copiar(antes, {"embeddable", "license", "publicStatsViewable", "publishAt", "selfDeclaredMadeForKids", "containsSyntheticMedia"});
				e.insert("privacyStatus", t.info.privacidade);
				if (t.info.privacidade != "private")
					e.remove("publishAt");
				corpo.insert("status", e);
				partes += ",status";
			}
			t.chamar("PUT", "/videos", {{"part", partes}}, [](Trabalho &t2, const QJsonObject &) { t2.enviarCapa(); }, corpo);
		});
	}

	void enviarCapa()
	{
		const Resultado certo{true, !criada ? "Info.Aplicada" : info.privacidade.isEmpty() ? "Info.CriadaPrivada" : "Info.Criada", QString()};
		if (info.capa.isEmpty()) {
			fim(certo);
			return;
		}
		QFile f(info.capa);
		const QString marca = live + "|" + info.capa + "|" + QString::number(QFileInfo(f).lastModified().toMSecsSinceEpoch());
		if (marca == *capa) {
			fim(certo);
			return;
		}
		if (f.size() > 50 * 1024 * 1024 || !f.open(QIODevice::ReadOnly)) {
			fim({false, "Info.CapaSumiu", info.capa});
			return;
		}
		const QByteArray dados = f.readAll();
		conta->chamar("POST", enderecos().youtubeEnvio + "/thumbnails/set?" + formulario({{"videoId", live}, {"uploadType", "media"}}),
			      [eu = shared_from_this(), marca, certo](int codigo, const QByteArray &d) {
				      if (codigo == 200) {
					      *eu->capa = marca;
					      eu->fim(certo);
					      return;
				      }
				      Resultado r = explicar(codigo, d);
				      if (codigo == 403 && r.chave != "Info.Cota")
					      r.chave = "Info.CapaRecusada";
				      eu->fim(r);
			      },
			      dados, dados.startsWith("\x89PNG") ? "image/png" : "image/jpeg");
	}
};
} // namespace

void aplicarYouTube(Conta &c, const ConfigInfo &i, const QString &chave, std::shared_ptr<QString> capa, Fim fim)
{
	auto t = std::make_shared<Trabalho>();
	t->conta = &c;
	t->info = i;
	t->chave = chave;
	t->capa = std::move(capa);
	t->fim = std::move(fim);
	t->comecar();
}
