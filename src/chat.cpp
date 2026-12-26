#include "chat.hpp"
#include "contas.hpp"
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QUuid>
#include <util/base.h>

// Texto de fora: sem caracteres de controle nem os que invertem a direcao da escrita
static QString limpar(const QString &t, int maximo)
{
	QString r;
	for (const QChar c : t) {
		const char16_t u = c.unicode();
		const bool direcao = (u >= 0x202A && u <= 0x202E) || (u >= 0x2066 && u <= 0x2069) || u == 0x200E || u == 0x200F;
		if (u == '\n' || u == '\t' || u == 0x2028 || u == 0x2029)
			r += ' ';
		else if (c.category() != QChar::Other_Control && !direcao)
			r += c;
	}
	r = r.trimmed();
	return r.size() > maximo ? r.left(maximo) + QChar(0x2026) : r;
}

Chat::Chat(Plataforma p, QObject *pai) : QObject(pai), plataforma(p)
{
	espera_.setSingleShot(true);
	connect(&espera_, &QTimer::timeout, this, [this] { conectar(); });
	vigia_.setInterval(1000);
	connect(&vigia_, &QTimer::timeout, this, &Chat::vigiar);
	connect(&conexao_, &Conexao::aberta, this, [this] {
		silencio_ = 0;
		vigia_.start();
		aoAbrir();
	});
	connect(&conexao_, &Conexao::texto, this, [this](const QByteArray &d) {
		silencio_ = 0;
		aoTexto(d);
	});
	connect(&conexao_, &Conexao::respondeu, this, [this](int c, const QByteArray &d) { aoResponder(c, d); });
	connect(&conexao_, &Conexao::caiu, this, [this](const QString &m) { tentarDeNovo(m); });
}

void Chat::mudar(Estado e)
{
	if (estado_ == e)
		return;
	estado_ = e;
	emit mudou();
}

void Chat::ligar(const QString &canal)
{
	desligar();
	if (canal.trimmed().isEmpty())
		return;
	canal_ = normalizar(canal.trimmed());
	if (canal_.isEmpty()) {
		canalInvalido();
		return;
	}
	mudar(Estado::Conectando);
	conectar();
}

void Chat::desligar()
{
	espera_.stop();
	vigia_.stop();
	conexao_.fechar();
	canal_.clear();
	falhas_ = 0;
	mudar(Estado::Desligado);
}

void Chat::ligado()
{
	falhas_ = 0;
	if (estado_ != Estado::Ligado)
		blog(LOG_INFO, "[squelch-panel] chat %d ligado", int(plataforma));
	mudar(Estado::Ligado);
}

void Chat::canalInvalido()
{
	parar(Estado::CanalInvalido);
}

void Chat::parar(Estado motivo)
{
	espera_.stop();
	vigia_.stop();
	conexao_.fechar();
	mudar(motivo);
}

void Chat::voltarEm(int ms)
{
	espera_.start(ms);
}

void Chat::tentarDeNovo(const QString &motivo)
{
	vigia_.stop();
	conexao_.fechar();
	const int segundos = qMin(60, 2 << qMin(falhas_, 5));
	falhas_++;
	blog(LOG_INFO, "[squelch-panel] chat %d caiu (%s), nova tentativa em %d s", int(plataforma), motivo.toUtf8().constData(), segundos);
	mudar(Estado::Reconectando);
	espera_.start(segundos * 1000 + QRandomGenerator::global()->bounded(1000));
}

void Chat::vigiar()
{
	// Conexao morta nem sempre avisa: depois de 60 s calada pergunta, depois de 75 s refaz
	silencio_++;
	if (silencio_ == 60)
		conexao_.enviar(sinalDeVida());
	else if (silencio_ >= 75)
		tentarDeNovo("sem resposta");
}

// Twitch: IRC por WebSocket, leitura anonima

QString ChatTwitch::normalizar(const QString &c) const
{
	QString r = c.toLower();
	r.remove(QRegularExpression("^(https?://)?(www\\.)?twitch\\.tv/")).remove(QRegularExpression("[/?].*$")).remove('@');
	return QRegularExpression("^[a-z0-9_]{1,25}$").match(r).hasMatch() ? r : QString();
}

void ChatTwitch::conectar()
{
	conexao_.abrirSocket(QUrl("wss://irc-ws.chat.twitch.tv/"));
}

void ChatTwitch::aoAbrir()
{
	conexao_.enviar("CAP REQ :twitch.tv/tags twitch.tv/commands\r\n");
	conexao_.enviar("PASS SCHMOOPIIE\r\n");
	conexao_.enviar("NICK justinfan" + QByteArray::number(QRandomGenerator::global()->bounded(10000, 99999)) + "\r\n");
	conexao_.enviar("JOIN #" + canal_.toUtf8() + "\r\n");
	// Canal que nao existe nao gera erro nenhum, so silencio
	const int esta = ++tentativa_;
	QTimer::singleShot(10000, this, [this, esta] {
		if (esta == tentativa_ && estado() == Estado::Conectando)
			canalInvalido();
	});
}

void ChatTwitch::aoTexto(const QByteArray &dados)
{
	for (const QString &l : QString::fromUtf8(dados).split("\r\n", Qt::SkipEmptyParts)) {
		if (canal_.isEmpty())
			return;
		linha(l);
	}
}

static QHash<QString, QString> lerEtiquetas(const QString &t)
{
	QHash<QString, QString> r;
	for (const QString &par : t.split(';')) {
		const int i = par.indexOf('=');
		QString v = i < 0 ? QString() : par.mid(i + 1), limpo;
		for (int k = 0; k < v.size(); k++) {
			if (v[k] != '\\') {
				limpo += v[k];
				continue;
			}
			if (++k >= v.size())
				break;
			limpo += v[k] == 's' ? QChar(' ') : v[k] == ':' ? QChar(';') : v[k] == 'r' || v[k] == 'n' ? QChar(' ') : v[k];
		}
		r.insert(i < 0 ? par : par.left(i), limpo);
	}
	return r;
}

void ChatTwitch::linha(const QString &l)
{
	// [@etiquetas ][:origem ]COMANDO parametros[ :final]
	QString resto = l;
	QHash<QString, QString> e;
	if (resto.startsWith('@')) {
		const int i = resto.indexOf(' ');
		e = lerEtiquetas(resto.mid(1, i - 1));
		resto = i < 0 ? QString() : resto.mid(i + 1);
	}
	QString origem;
	if (resto.startsWith(':')) {
		const int i = resto.indexOf(' ');
		origem = resto.mid(1, i - 1);
		resto = i < 0 ? QString() : resto.mid(i + 1);
	}
	const int f = resto.indexOf(" :");
	const QString final = f < 0 ? QString() : resto.mid(f + 2);
	const QString comando = (f < 0 ? resto : resto.left(f)).section(' ', 0, 0);

	if (comando == "PING") {
		conexao_.enviar("PONG :" + final.toUtf8() + "\r\n");
	} else if (comando == "ROOMSTATE") {
		ligado();
	} else if (comando == "RECONNECT") {
		tentarDeNovo("pedido da Twitch");
	} else if (comando == "PRIVMSG" || comando == "USERNOTICE") {
		Mensagem m;
		m.plataforma = plataforma;
		m.id = e.value("id");
		m.usuario = comando == "PRIVMSG" ? origem.section('!', 0, 0) : e.value("login");
		m.autor = limpar(e.value("display-name"), 60);
		if (m.autor.isEmpty())
			m.autor = limpar(m.usuario, 60);
		m.cor = QColor(e.value("color"));
		m.dono = e.value("badges").contains("broadcaster/");
		m.mod = e.value("mod") == "1" || e.value("badges").contains("moderator/");
		if (comando == "USERNOTICE") {
			Mensagem aviso = m;
			aviso.evento = true;
			aviso.texto = limpar(e.value("system-msg"), 500);
			if (!aviso.texto.isEmpty())
				emit mensagem(aviso);
		}
		m.texto = final;
		if (m.texto.startsWith("\u0001ACTION ")) // comando /me
			m.texto.remove(0, 8);
		m.texto = limpar(m.texto, 500);
		if (!m.texto.isEmpty())
			emit mensagem(m);
	} else if (comando == "CLEARMSG") {
		emit apagada(plataforma, e.value("target-msg-id"));
	} else if (comando == "CLEARCHAT") {
		if (final.isEmpty())
			emit limpo(plataforma);
		else
			emit autorApagado(plataforma, final);
	}
}

// Kick: leitura publica do mesmo canal que o site usa. Nao e uma API oficial e pode mudar;
// por isso a chave de conexao e perguntada a Kick a cada conexao, nunca guardada.

QString ChatKick::normalizar(const QString &c) const
{
	QString r = c.toLower();
	r.remove(QRegularExpression("^(https?://)?(www\\.)?kick\\.com/")).remove(QRegularExpression("[/?].*$")).remove('@');
	r.replace('_', '-');
	return QRegularExpression("^[a-z0-9-]{1,50}$").match(r).hasMatch() ? r : QString();
}

void ChatKick::conectar()
{
	if (salaDe_ != canal_ || sala_.isEmpty()) {
		passo_ = Passo::Sala;
		conexao_.pedir(QUrl("https://kick.com/api/v2/channels/" + canal_ + "/chatroom"));
		return;
	}
	passo_ = Passo::Chave;
	const QJsonObject corpo{{"client", QJsonObject{{"id", QUuid::createUuid().toString(QUuid::WithoutBraces)}, {"type", "web"}}},
				{"capabilities", QJsonObject{{"accepted_providers", QJsonArray{QJsonObject{{"provider", "pusher"}}}}}}};
	conexao_.pedir(QUrl("https://web.kick.com/api/v1/realtime/connection"), QJsonDocument(corpo).toJson(QJsonDocument::Compact));
}

void ChatKick::aoResponder(int codigo, const QByteArray &corpo)
{
	if (passo_ == Passo::Sala && codigo == 404) {
		canalInvalido();
		return;
	}
	const QJsonObject o = QJsonDocument::fromJson(corpo).object();
	if (codigo == 200 && passo_ == Passo::Sala) {
		const qint64 id = o.value("id").toInteger();
		if (id > 0) {
			sala_ = QString::number(id);
			salaDe_ = canal_;
			conectar();
			return;
		}
	} else if (codigo == 200) {
		const QJsonObject c = o.value("data").toObject().value("connections").toArray().first().toObject().value("credentials").toObject();
		const QString chave = c.value("app_key").toString(), regiao = c.value("cluster").toString();
		static const QRegularExpression simples("^[A-Za-z0-9-]{1,64}$");
		if (simples.match(chave).hasMatch() && simples.match(regiao).hasMatch()) {
			passo_ = Passo::Chat;
			conexao_.abrirSocket(QUrl("wss://ws-" + regiao + ".pusher.com/app/" + chave + "?protocol=7&client=js&version=8.4.0&flash=false"));
			return;
		}
	}
	tentarDeNovo(QString("resposta %1 no passo %2").arg(codigo).arg(int(passo_)));
}

void ChatKick::aoAbrir()
{
	const QJsonObject o{{"event", "pusher:subscribe"}, {"data", QJsonObject{{"auth", ""}, {"channel", "chatrooms." + sala_ + ".v2"}}}};
	conexao_.enviar(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

void ChatKick::aoTexto(const QByteArray &dados)
{
	const QJsonObject o = QJsonDocument::fromJson(dados).object();
	const QString evento = o.value("event").toString();
	// "data" vem como texto JSON dentro do JSON
	const QJsonValue bruto = o.value("data");
	const QJsonObject d = bruto.isString() ? QJsonDocument::fromJson(bruto.toString().toUtf8()).object() : bruto.toObject();

	if (evento == "pusher_internal:subscription_succeeded") {
		ligado();
	} else if (evento == "pusher:error") {
		tentarDeNovo(QString("erro %1").arg(d.value("code").toInt()));
	} else if (evento == "pusher:ping") {
		conexao_.enviar(R"({"event":"pusher:pong","data":{}})");
	} else if (evento == "App\\Events\\ChatMessageEvent") {
		const QJsonObject s = d.value("sender").toObject(), i = s.value("identity").toObject();
		Mensagem m;
		m.plataforma = plataforma;
		m.id = d.value("id").toString();
		m.usuario = s.value("slug").toString().toLower();
		m.autor = limpar(s.value("username").toString(), 60);
		m.cor = QColor(i.value("color").toString());
		for (const QJsonValue &b : i.value("badges").toArray()) {
			const QString tipo = b.toObject().value("type").toString();
			m.dono |= tipo == "broadcaster";
			m.mod |= tipo == "moderator";
		}
		static const QRegularExpression emote("\\[emote:\\d+:([^\\]]*)\\]");
		m.texto = limpar(d.value("content").toString().replace(emote, "\\1"), 500);
		if (!m.texto.isEmpty() && !m.autor.isEmpty())
			emit mensagem(m);
	} else if (evento == "App\\Events\\MessageDeletedEvent") {
		emit apagada(plataforma, d.value("message").toObject().value("id").toString());
	} else if (evento == "App\\Events\\UserBannedEvent") {
		emit autorApagado(plataforma, d.value("user").toObject().value("slug").toString().toLower());
	} else if (evento == "App\\Events\\ChatroomClearEvent") {
		emit limpo(plataforma);
	}
}

// YouTube

ChatYouTube::ChatYouTube(Conta *conta, QObject *pai) : Chat(Plataforma::YouTube, pai), conta_(conta)
{
	connect(&conexao_, &Conexao::pedaco, this, [this](const QByteArray &d) { aoPedaco(d); });
}

void ChatYouTube::desligar()
{
	vez_++;
	sala_.clear();
	pagina_.clear();
	desde_ = QDateTime();
	Chat::desligar();
}

void ChatYouTube::conectar()
{
	if (!desde_.isValid())
		desde_ = QDateTime::currentDateTimeUtc().addSecs(-60);
	if (sala_.isEmpty()) {
		procurar();
		return;
	}
	const int esta = vez_;
	conta_->comToken([eu = QPointer<ChatYouTube>(this), esta](const QByteArray &token) {
		if (!eu || esta != eu->vez_)
			return;
		if (token.isEmpty()) {
			eu->tentarDeNovo("conta");
			return;
		}
		QList<QPair<QByteArray, QString>> campos{{"liveChatId", eu->sala_}, {"part", "id,snippet,authorDetails"}};
		if (!eu->pagina_.isEmpty())
			campos.emplaceBack("pageToken", eu->pagina_);
		eu->token_ = token;
		eu->resto_.clear();
		eu->lido_ = eu->nivel_ = 0;
		eu->inicio_ = -1;
		eu->emTexto_ = eu->escapado_ = eu->acabou_ = false;
		eu->ciclo_.start();
		Pedido p;
		p.url = QUrl::fromEncoded(enderecos().youtubeApi.toUtf8() + "/liveChat/messages/stream?" + formulario(campos));
		p.cabecalhos = "Accept: application/json\r\nAuthorization: Bearer " + token;
		p.aosPoucos = true;
		eu->conexao_.pedir(p);
	});
}

void ChatYouTube::procurar()
{
	const int esta = vez_;
	conta_->chamar("GET", enderecos().youtubeApi + "/liveBroadcasts?part=snippet&broadcastStatus=active",
		       [eu = QPointer<ChatYouTube>(this), esta](int codigo, const QByteArray &corpo) {
			       if (!eu || esta != eu->vez_)
				       return;
			       if (codigo == 403 && (corpo.contains("quotaExceeded") || corpo.contains("dailyLimitExceeded"))) {
				       eu->parar(Estado::SemCota);
				       return;
			       }
			       if (codigo != 200) {
				       eu->tentarDeNovo(QString("resposta %1").arg(codigo));
				       return;
			       }
			       const QJsonObject o = QJsonDocument::fromJson(corpo).object();
			       eu->sala_ = o.value("items").toArray().first().toObject().value("snippet").toObject().value("liveChatId").toString();
			       if (!eu->sala_.isEmpty())
				       eu->conectar();
			       else if (eu->transmitindo && !eu->transmitindo())
				       eu->desligar();
			       else
				       eu->voltarEm(20000); // a live leva alguns segundos para entrar no ar
		       });
}

// A resposta e uma lista JSON escrita aos poucos: separa cada objeto completo
void ChatYouTube::aoPedaco(const QByteArray &parte)
{
	ligado();
	resto_ += parte;
	for (; lido_ < resto_.size(); lido_++) {
		const char c = resto_[lido_];
		if (emTexto_) {
			if (escapado_)
				escapado_ = false;
			else if (c == '\\')
				escapado_ = true;
			else if (c == '"')
				emTexto_ = false;
		} else if (c == '"') {
			emTexto_ = true;
		} else if (c == '{') {
			if (nivel_++ == 0)
				inicio_ = lido_;
		} else if (c == '}' && nivel_ > 0 && --nivel_ == 0) {
			const QByteArray um = resto_.mid(inicio_, lido_ - inicio_ + 1);
			resto_.remove(0, lido_ + 1);
			lido_ = -1;
			const int esta = vez_;
			lote(QJsonDocument::fromJson(um).object());
			if (esta != vez_)
				return;
		}
	}
	if (resto_.size() > 4 * 1024 * 1024)
		tentarDeNovo("resposta grande demais");
}

void ChatYouTube::lote(const QJsonObject &o)
{
	const QString pagina = o.value("nextPageToken").toString();
	if (!pagina.isEmpty())
		pagina_ = pagina;
	acabou_ |= !o.value("offlineAt").toString().isEmpty();
	for (const QJsonValue &v : o.value("items").toArray()) {
		const QJsonObject i = v.toObject(), s = i.value("snippet").toObject(), a = i.value("authorDetails").toObject();
		const QString tipo = s.value("type").toString();
		ultima_.start();
		if (tipo == "messageDeletedEvent") {
			emit apagada(plataforma, s.value("messageDeletedDetails").toObject().value("deletedMessageId").toString());
			continue;
		}
		if (tipo == "userBannedEvent") {
			emit autorApagado(plataforma, s.value("userBannedDetails").toObject().value("bannedUserDetails").toObject().value("channelId").toString());
			continue;
		}
		if (tipo == "chatEndedEvent") {
			acabou_ = true;
			continue;
		}
		const QDateTime hora = QDateTime::fromString(s.value("publishedAt").toString(), Qt::ISODate);
		if (hora.isValid() && hora < desde_)
			continue;
		Mensagem m;
		m.plataforma = plataforma;
		m.id = i.value("id").toString();
		m.usuario = a.value("channelId").toString();
		m.autor = limpar(a.value("displayName").toString(), 60);
		if (m.autor.startsWith('@'))
			m.autor.remove(0, 1);
		m.dono = a.value("isChatOwner").toBool();
		m.mod = a.value("isChatModerator").toBool();
		m.evento = tipo != "textMessageEvent"; // apoio, membro novo etc.
		m.texto = limpar(s.value("displayMessage").toString(), 500);
		if (!m.texto.isEmpty() && (m.evento || !m.autor.isEmpty()))
			emit mensagem(m);
	}
}

void ChatYouTube::aoResponder(int codigo, const QByteArray &corpo)
{
	if (codigo == 200) {
		ligado();
		if (acabou_) {
			sala_.clear();
			pagina_.clear();
			voltarEm(5000);
			return;
		}
		const bool agitado = ultima_.isValid() && ultima_.elapsed() < 120000;
		voltarEm(int(qMax<qint64>(1000, (agitado ? 15000 : 25000) - ciclo_.elapsed())));
	} else if (codigo == 403 && (corpo.contains("quotaExceeded") || corpo.contains("dailyLimitExceeded"))) {
		blog(LOG_INFO, "[squelch-panel] chat do YouTube: cota do dia acabou");
		parar(Estado::SemCota);
	} else {
		if (codigo == 401)
			conta_->recusado(token_);
		if (codigo == 404 || corpo.contains("liveChatEnded") || corpo.contains("liveChatDisabled") || corpo.contains("pageTokenInvalid")) {
			sala_.clear();
			pagina_.clear();
		}
		tentarDeNovo(QString("resposta %1").arg(codigo));
	}
}