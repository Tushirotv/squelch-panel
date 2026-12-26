#include "contas.hpp"
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrlQuery>
#include <util/base.h>
#include <algorithm>

Enderecos &enderecos()
{
	static Enderecos e = [] {
		Enderecos x;
		x.twitchApp = "24q052vxxxxh8so2loz1v8pzq3yfuk";
		x.twitchAppAntigo = "oaxxnjktcuzgmu3f17ir03pga5z4mo";
		return x;
	}();
	return e;
}

QByteArray formulario(const QList<QPair<QByteArray, QString>> &campos)
{
	QByteArray r;
	for (const auto &c : campos)
		r += (r.isEmpty() ? "" : "&") + c.first + "=" + QUrl::toPercentEncoding(c.second);
	return r;
}

static QString sorteio(int tamanho)
{
	static const char letras[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
	QString r;
	for (int i = 0; i < tamanho; i++)
		r += QLatin1Char(letras[QRandomGenerator::system()->bounded(62)]);
	return r;
}

static QJsonObject objeto(const QByteArray &corpo)
{
	return QJsonDocument::fromJson(corpo).object();
}

// Servidor minimo, so neste computador, que recebe a volta do navegador depois da autorizacao
class Retorno : public QObject {
public:
	// codigo vazio: a pessoa recusou
	Retorno(const QString &estado, std::function<void(const QString &)> fim, QObject *pai) : QObject(pai), estado_(estado), fim_(std::move(fim))
	{
		for (QTcpServer *s : {&v4_, &v6_})
			connect(s, &QTcpServer::newConnection, this, [this, s] {
				while (QTcpSocket *c = s->nextPendingConnection())
					atender(c);
			});
	}

	bool ouvir(quint16 porta)
	{
		if (!v4_.listen(QHostAddress::LocalHost, porta))
			return false;
		v6_.listen(QHostAddress::LocalHostIPv6, v4_.serverPort()); // "localhost" pode ser qualquer um dos dois
		return true;
	}

	quint16 porta() const { return v4_.serverPort(); }

private:
	void atender(QTcpSocket *c)
	{
		connect(c, &QTcpSocket::disconnected, c, &QObject::deleteLater);
		QTimer::singleShot(10000, c, [c] { c->abort(); });
		connect(c, &QTcpSocket::readyRead, this, [this, c] {
			if (c->property("lido").toBool())
				return;
			const QByteArray visto = c->peek(8192);
			const qsizetype fim = visto.indexOf("\r\n");
			if (fim < 0) {
				if (visto.size() >= 8192)
					c->abort();
				return;
			}
			c->setProperty("lido", true);
			const QList<QByteArray> linha = visto.left(fim).split(' ');
			const QUrlQuery q(QUrl::fromEncoded(linha.value(1)));
			auto valor = [&](const char *nome) { return q.queryItemValue(nome, QUrl::FullyDecoded); };
			const bool nossa = linha.value(0) == "GET" && valor("state") == estado_ && fim_;
			const QString codigo = valor("code");
			const char *texto = !nossa ? "Nada aqui." : codigo.isEmpty() ? "A conta n&atilde;o foi autorizada. Pode fechar esta aba." : "Tudo certo. Pode fechar esta aba e voltar ao OBS.";
			const QByteArray pagina = QByteArray("<!doctype html><meta charset=utf-8><title>Squelch Panel</title><body style=\"margin:0;height:100vh;"
							     "display:grid;place-items:center;background:#1d1f26;color:#fff;font:18px sans-serif\"><p>") + texto + "</p>";
			c->write(QByteArray("HTTP/1.1 ") + (nossa ? "200 OK" : "404 Not Found") +
				 "\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\nContent-Length: " +
				 QByteArray::number(pagina.size()) + "\r\n\r\n" + pagina);
			c->disconnectFromHost();
			if (!nossa)
				return;
			v4_.close();
			v6_.close();
			const auto f = std::move(fim_);
			fim_ = nullptr;
			// Fora deste aviso, porque quem recebe pode apagar este servidor
			QTimer::singleShot(0, this, [f, codigo] { f(codigo); });
		});
	}

	QTcpServer v4_, v6_;
	QString estado_;
	std::function<void(const QString &)> fim_;
};

Conta::Conta(Plataforma p, QObject *pai) : QObject(pai), plataforma(p)
{
	prazo_.setSingleShot(true);
	connect(&prazo_, &QTimer::timeout, this, [this] {
		if (estado_ == Estado::Autorizando) {
			cancelar();
			mudar(estado_, "Conta.Demorou");
		}
	});
}

Conta::~Conta()
{
	encerrar();
}

void Conta::encerrar()
{
	encerrada_ = true;
	vez_++;
	prazo_.stop();
	fila_.clear();
	delete retorno_;
	retorno_ = nullptr;
	qDeleteAll(findChildren<Conexao *>());
}

void Conta::mudar(Estado e, const QString &erro)
{
	if (e != Estado::Autorizando)
		codigo_.clear();
	estado_ = e;
	erro_ = erro;
	if (!encerrada_)
		emit mudou();
}

void Conta::carregar(const ConfigConta &c)
{
	vez_++;
	prazo_.stop();
	delete retorno_;
	retorno_ = nullptr;
	qDeleteAll(findChildren<Conexao *>());
	renovando_ = false;
	acesso_.clear();
	config_ = c;
	if (plataforma == Plataforma::Twitch && !config_.app.isEmpty() && config_.app == enderecos().twitchAppAntigo)
		config_ = ConfigConta(); // a autorizacao dele nao serve para o novo
	if (plataforma == Plataforma::Twitch && config_.app.isEmpty())
		config_.app = enderecos().twitchApp;
	soltarFila(QByteArray());
	const bool temApp = !config_.app.isEmpty() && (!precisaSegredo() || !c.segredo.isEmpty());
	mudar(!temApp ? Estado::SemApp : config_.renovar.isEmpty() ? Estado::Desligada : Estado::Ligada);
	if (estado_ == Estado::Ligada)
		renovar(); // confere a autorizacao e, na Twitch, evita que ela venca por falta de uso
}

void Conta::definirApp(const QString &app, const QString &segredo)
{
	if (app == config_.app && segredo == config_.segredo)
		return;
	ConfigConta c;
	c.app = app;
	c.segredo = segredo;
	carregar(c);
	emit guardar();
}

void Conta::cancelar()
{
	vez_++;
	prazo_.stop();
	delete retorno_;
	retorno_ = nullptr;
	if (estado_ == Estado::Autorizando)
		mudar(config_.renovar.isEmpty() ? Estado::Desligada : Estado::Vencida);
}

void Conta::desligar()
{
	const Enderecos &e = enderecos();
	const QByteArray tipo = "Content-Type: application/x-www-form-urlencoded";
	const auto nada = [](int, const QByteArray &) {};
	const QString token = acesso_.isEmpty() ? config_.renovar : QString::fromLatin1(acesso_);
	if (!token.isEmpty()) { // avisa a plataforma que a autorizacao acabou
		if (plataforma == Plataforma::Twitch)
			pedir("POST", e.twitchId + "/revoke", tipo, formulario({{"client_id", config_.app}, {"token", token}}), nada);
		else if (plataforma == Plataforma::Kick)
			pedir("POST", e.kickId + "/revoke", tipo + "\r\nAuthorization: Basic " + (config_.app + ":" + config_.segredo).toUtf8().toBase64(),
			      formulario({{"token", token}}), nada);
		else
			pedir("POST", e.googleId + "/revoke", tipo, formulario({{"token", token}}), nada);
	}
	cancelar();
	acesso_.clear();
	config_.renovar.clear();
	config_.nome.clear();
	config_.id.clear();
	soltarFila(QByteArray());
	mudar(config_.app.isEmpty() ? Estado::SemApp : Estado::Desligada);
	emit guardar();
}

void Conta::pedir(const QByteArray &metodo, const QString &url, const QByteArray &cabecalhos, const QByteArray &corpo, Resposta fim)
{
	if (encerrada_)
		return;
	auto *c = new Conexao(this);
	connect(c, &Conexao::respondeu, this, [c, fim](int codigo, const QByteArray &d) {
		c->deleteLater();
		fim(codigo, d);
	});
	connect(c, &Conexao::caiu, this, [c, fim](const QString &motivo) {
		c->deleteLater();
		fim(0, motivo.toUtf8());
	});
	Pedido p;
	p.metodo = metodo;
	p.url = QUrl::fromEncoded(url.toUtf8());
	p.cabecalhos = "Accept: application/json" + (cabecalhos.isEmpty() ? QByteArray() : "\r\n" + cabecalhos);
	p.corpo = corpo;
	c->pedir(p);
}

QByteArray Conta::cabecalhos(const QByteArray &token) const
{
	QByteArray r = "Authorization: Bearer " + token;
	if (plataforma == Plataforma::Twitch)
		r += "\r\nClient-Id: " + config_.app.toLatin1();
	return r;
}

QString Conta::enderecoToken() const
{
	const Enderecos &e = enderecos();
	return (plataforma == Plataforma::Twitch ? e.twitchId : plataforma == Plataforma::Kick ? e.kickId : e.googleId) + "/token";
}

static bool simples(const QString &t) // vai em cabecalho: so caracteres visiveis
{
	return !t.isEmpty() && t.size() < 8192 && std::all_of(t.begin(), t.end(), [](QChar c) { return c > ' ' && c <= '~'; });
}

bool Conta::receberToken(const QByteArray &corpo)
{
	const QJsonObject o = objeto(corpo);
	const QString acesso = o.value("access_token").toString(), novo = o.value("refresh_token").toString();
	if (!simples(acesso))
		return false;
	acesso_ = acesso.toLatin1();
	const QJsonValue v = o.value("expires_in"); // a Kick documenta como texto
	const qint64 segundos = v.isString() ? v.toString().toLongLong() : v.toInteger();
	validade_ = (segundos > 0 ? segundos : 3600) * 1000;
	idade_.start();
	if (!novo.isEmpty())
		config_.renovar = novo;
	return true;
}

void Conta::soltarFila(const QByteArray &token)
{
	const auto fila = std::move(fila_);
	fila_.clear();
	for (const auto &f : fila)
		f(token);
}

void Conta::comToken(std::function<void(const QByteArray &)> f)
{
	if (encerrada_)
		return;
	if (estado_ != Estado::Ligada && !(estado_ == Estado::Autorizando && !acesso_.isEmpty())) {
		f(QByteArray());
		return;
	}
	if (!renovando_ && !acesso_.isEmpty() && idade_.elapsed() < validade_ - 60000) {
		f(acesso_);
		return;
	}
	fila_.append(std::move(f));
	renovar();
}

void Conta::recusado(const QByteArray &token)
{
	if (token == acesso_)
		acesso_.clear();
}

void Conta::renovar()
{
	if (renovando_)
		return;
	renovando_ = true;
	QList<QPair<QByteArray, QString>> campos{{"grant_type", "refresh_token"}, {"refresh_token", config_.renovar}, {"client_id", config_.app}};
	if (precisaSegredo())
		campos.emplaceBack("client_secret", config_.segredo);
	pedir("POST", enderecoToken(), "Content-Type: application/x-www-form-urlencoded", formulario(campos), [this](int codigo, const QByteArray &corpo) {
		renovando_ = false;
		if (codigo == 200 && receberToken(corpo)) {
			emit guardar(); // na Twitch o anterior ja nao vale mais
			soltarFila(acesso_);
			return;
		}
		const bool semSegredo = plataforma == Plataforma::Twitch && corpo.contains("missing client secret"); // app cadastrado como Confidencial
		blog(LOG_INFO, "[squelch-panel] conta %d: renovacao respondeu %d%s", int(plataforma), codigo, semSegredo ? ", o app exige segredo" : "");
		acesso_.clear();
		if (codigo == 400 || codigo == 401)
			mudar(Estado::Vencida, semSegredo ? "Conta.Confidencial" : QString());
		soltarFila(QByteArray());
	});
}

void Conta::chamar(const QByteArray &metodo, const QString &url, Resposta fim, const QByteArray &corpo, const QByteArray &tipo)
{
	comToken([=, this](const QByteArray &token) {
		if (token.isEmpty()) {
			fim(estado_ == Estado::Ligada ? 0 : 401, QByteArray());
			return;
		}
		const QByteArray extra = corpo.isEmpty() ? QByteArray() : "\r\nContent-Type: " + tipo;
		pedir(metodo, url, cabecalhos(token) + extra, corpo, [=, this](int codigo, const QByteArray &d) {
			if (codigo != 401) {
				fim(codigo, d);
				return;
			}
			recusado(token);
			comToken([=, this](const QByteArray &outro) { // uma segunda chance, com token novo
				if (outro.isEmpty())
					fim(estado_ == Estado::Ligada ? 0 : 401, QByteArray());
				else
					pedir(metodo, url, cabecalhos(outro) + extra, corpo, fim);
			});
		});
	});
}

void Conta::autorizar()
{
	if (encerrada_ || estado_ == Estado::SemApp)
		return;
	cancelar();
	acesso_.clear();
	mudar(Estado::Autorizando);
	prazo_.start(10 * 60 * 1000);
	if (plataforma == Plataforma::Twitch)
		autorizarTwitch();
	else
		autorizarNavegador();
}

// Twitch: a pessoa confirma um codigo no site; nao precisa de segredo nem de servidor de volta
void Conta::autorizarTwitch()
{
	const int esta = vez_;
	pedir("POST", enderecos().twitchId + "/device", "Content-Type: application/x-www-form-urlencoded",
	      formulario({{"client_id", config_.app}, {"scopes", "channel:manage:broadcast"}}), [this, esta](int codigo, const QByteArray &corpo) {
		      if (esta != vez_)
			      return;
		      const QJsonObject o = objeto(corpo);
		      const QUrl pagina(o.value("verification_uri").toString());
		      const QString aparelho = o.value("device_code").toString();
		      if (codigo != 200 || aparelho.isEmpty() || pagina.scheme() != "https" || pagina.host() != "www.twitch.tv") {
			      cancelar();
			      mudar(estado_, codigo ? "Conta.AppRecusado" : "Info.SemConexao");
			      return;
		      }
		      codigo_ = o.value("user_code").toString().left(20);
		      emit mudou();
		      emit abrir(pagina);
		      perguntarTwitch(aparelho, qBound(1, o.value("interval").toInt(5), 30));
	      });
}

void Conta::perguntarTwitch(const QString &aparelho, int intervalo)
{
	const int esta = vez_;
	QTimer::singleShot(intervalo * 1000, this, [=, this] {
		if (esta != vez_)
			return;
		pedir("POST", enderecoToken(), "Content-Type: application/x-www-form-urlencoded",
		      formulario({{"client_id", config_.app}, {"scopes", "channel:manage:broadcast"}, {"device_code", aparelho},
				  {"grant_type", "urn:ietf:params:oauth:grant-type:device_code"}}),
		      [=, this](int codigo, const QByteArray &corpo) {
			      if (esta != vez_)
				      return;
			      if (codigo == 200 && receberToken(corpo)) {
				      identificar();
			      } else if (codigo == 0 || codigo >= 500 || corpo.contains("authorization_pending")) {
				      perguntarTwitch(aparelho, intervalo);
			      } else {
				      cancelar();
				      mudar(estado_, "Conta.NaoAutorizada");
			      }
		      });
	});
}

// Kick e Google: a pessoa autoriza no navegador, que volta para um endereco deste computador
void Conta::autorizarNavegador()
{
	const bool kick = plataforma == Plataforma::Kick;
	const QString estado = sorteio(32), verificador = sorteio(64);
	const int esta = vez_;
	QString *volta = new QString;
	const std::shared_ptr<QString> guarda(volta);
	retorno_ = new Retorno(estado, [=, this](const QString &codigo) {
		if (esta != vez_)
			return;
		if (codigo.isEmpty()) {
			cancelar();
			mudar(estado_, "Conta.NaoAutorizada");
		} else {
			trocarCodigo(codigo, *guarda, verificador);
		}
	}, this);
	// O endereco da Kick e fixo no cadastro do app; o Google aceita qualquer porta deste computador
	if (!retorno_->ouvir(PORTA_RETORNO) && (kick || !retorno_->ouvir(0))) {
		cancelar();
		mudar(estado_, "Conta.PortaOcupada");
		return;
	}
	*volta = kick ? QString(RETORNO_KICK) : QString("http://127.0.0.1:%1").arg(retorno_->porta());
	const QString desafio = QString::fromLatin1(QCryptographicHash::hash(verificador.toLatin1(), QCryptographicHash::Sha256)
							    .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
	QList<QPair<QByteArray, QString>> campos{{"response_type", "code"}, {"client_id", config_.app}, {"redirect_uri", *volta}, {"state", estado},
						 {"code_challenge", desafio}, {"code_challenge_method", "S256"}};
	if (kick) {
		campos.emplaceBack("scope", "channel:read channel:write");
	} else {
		campos.emplaceBack("scope", "https://www.googleapis.com/auth/youtube");
		campos.emplaceBack("access_type", "offline");
		campos.emplaceBack("prompt", "consent");
	}
	emit abrir(QUrl::fromEncoded((kick ? enderecos().kickId + "/authorize" : enderecos().googleEntrar).toUtf8() + "?" + formulario(campos)));
}

void Conta::trocarCodigo(const QString &codigo, const QString &volta, const QString &verificador)
{
	const int esta = vez_;
	pedir("POST", enderecoToken(), "Content-Type: application/x-www-form-urlencoded",
	      formulario({{"grant_type", "authorization_code"}, {"client_id", config_.app}, {"client_secret", config_.segredo}, {"redirect_uri", volta},
			  {"code_verifier", verificador}, {"code", codigo}}),
	      [this, esta](int resposta, const QByteArray &corpo) {
		      if (esta != vez_)
			      return;
		      if (resposta == 200 && receberToken(corpo)) {
			      identificar();
			      return;
		      }
		      blog(LOG_INFO, "[squelch-panel] conta %d: autorizacao respondeu %d", int(plataforma), resposta);
		      cancelar();
		      mudar(estado_, resposta ? "Conta.AppRecusado" : "Info.SemConexao");
	      });
}

void Conta::identificar()
{
	const Enderecos &e = enderecos();
	const QString url = plataforma == Plataforma::Twitch ? e.twitchApi + "/users"
			    : plataforma == Plataforma::Kick ? e.kickApi + "/v1/channels"
							     : e.youtubeApi + "/channels?part=snippet&mine=true";
	const int esta = vez_;
	pedir("GET", url, cabecalhos(acesso_), QByteArray(), [this, esta](int codigo, const QByteArray &corpo) {
		if (esta != vez_)
			return;
		const QJsonObject o = objeto(corpo).value(plataforma == Plataforma::YouTube ? "items" : "data").toArray().first().toObject();
		QString nome, id;
		if (plataforma == Plataforma::Twitch) {
			nome = o.value("login").toString();
			id = o.value("id").toString();
		} else if (plataforma == Plataforma::Kick) {
			nome = o.value("slug").toString();
			id = QString::number(o.value("broadcaster_user_id").toInteger());
		} else {
			nome = o.value("snippet").toObject().value("title").toString();
			id = o.value("id").toString();
		}
		if (codigo != 200 || nome.isEmpty()) {
			blog(LOG_INFO, "[squelch-panel] conta %d: identificacao respondeu %d", int(plataforma), codigo);
			cancelar();
			mudar(estado_, codigo == 200 ? "Conta.SemCanal" : "Conta.NaoLeu");
			return;
		}
		config_.nome = nome.left(100);
		config_.id = id;
		prazo_.stop();
		mudar(Estado::Ligada);
		emit guardar();
		blog(LOG_INFO, "[squelch-panel] conta %d autorizada", int(plataforma));
	});
}

Contas::Contas(QObject *pai) : QObject(pai), twitch(Plataforma::Twitch, this), kick(Plataforma::Kick, this), youtube(Plataforma::YouTube, this)
{
	for (Conta *c : todas()) {
		connect(c, &Conta::mudou, this, &Contas::mudou);
		connect(c, &Conta::guardar, this, &Contas::salvar);
	}
	obs_frontend_add_event_callback(aoEvento, this);
}

Contas::~Contas()
{
	encerrar();
}

void Contas::encerrar()
{
	if (ouvindo_)
		obs_frontend_remove_event_callback(aoEvento, this);
	ouvindo_ = carregada_ = false;
	for (Conta *c : todas())
		c->encerrar();
}

void Contas::aoEvento(enum obs_frontend_event e, void *dado)
{
	if (e == OBS_FRONTEND_EVENT_FINISHED_LOADING || e == OBS_FRONTEND_EVENT_PROFILE_CHANGED)
		static_cast<Contas *>(dado)->carregar();
}

void Contas::carregar()
{
	carregada_ = false; // nada e salvo no perfil novo enquanto as contas do antigo saem
	const QList<ConfigConta> lidas = lerContas();
	const QList<Conta *> contas = todas();
	for (int i = 0; i < 3; i++)
		contas[i]->carregar(lidas[i]);
	carregada_ = true;
}

void Contas::salvar()
{
	if (carregada_)
		salvarContas({twitch.config(), kick.config(), youtube.config()});
}
