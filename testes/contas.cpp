// Contas, informacoes da live e chat do YouTube, contra testes/api.py
// Uso: teste.exe contas <porta do api.py> <pasta vazia para o perfil e as imagens>
#include <QAbstractItemView>
#include <QComboBox>
#include <QCompleter>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <QUrlQuery>
#include <cstdio>
#include <util/bmem.h>
#include "../src/painelinfo.hpp"

// O lado do OBS: pasta do perfil, eventos e transmissao
static QByteArray perfil;
static bool noAr = false;
static QList<QPair<obs_frontend_event_cb, void *>> ouvintes;
char *obs_frontend_get_current_profile_path(void)
{
	return perfil.isEmpty() ? nullptr : bstrdup(perfil.constData());
}
void obs_frontend_add_event_callback(obs_frontend_event_cb f, void *d)
{
	ouvintes.append({f, d});
}
void obs_frontend_remove_event_callback(obs_frontend_event_cb f, void *d)
{
	ouvintes.removeAll(QPair<obs_frontend_event_cb, void *>{f, d});
}
bool obs_frontend_streaming_active(void)
{
	return noAr;
}

extern void conferir(bool certo, const char *nome);
extern void esperar(int ms);

template<typename F> static bool ate(F f, int ms = 6000)
{
	for (int i = 0; i < ms / 20; i++) {
		if (f())
			return true;
		esperar(20);
	}
	return f();
}

int testarContas(const QString &porta, const QString &pasta)
{
	const QString raiz = "http://127.0.0.1:" + porta;
	enderecos() = {raiz + "/tw", raiz + "/helix", raiz + "/ki", raiz + "/kapi", raiz + "/go/auth", raiz + "/go", raiz + "/yt", raiz + "/yt/up"};
	auto pedir = [](const QString &url, const QByteArray &json, int *codigo = nullptr) {
		Conexao c;
		QByteArray r;
		bool fim = false;
		QObject::connect(&c, &Conexao::respondeu, [&](int k, const QByteArray &d) { r = d; fim = true; if (codigo) *codigo = k; });
		QObject::connect(&c, &Conexao::caiu, [&] { fim = true; });
		c.pedir(QUrl(url), json);
		ate([&] { return fim; });
		return r;
	};
	auto controle = [&](const QByteArray &json) { return QJsonDocument::fromJson(pedir(raiz + "/controle", json)).object(); };
	controle(R"({"zerar":true})");
	perfil = QDir(pasta).absolutePath().toUtf8();
	for (const char *f : {"squelch-panel-contas.json", "squelch-panel-info.json", "squelch-panel.json"})
		QFile::remove(QDir(pasta).filePath(f));

	auto *contas = new Contas();
	auto evento = [](enum obs_frontend_event e) {
		const auto copia = ouvintes;
		for (const auto &o : copia)
			o.first(e, o.second);
	};
	auto *painel = new PainelInfo(contas);
	painel->resize(300, 420);
	evento(OBS_FRONTEND_EVENT_FINISHED_LOADING);
	conferir(contas->twitch.estado() == Conta::Estado::SemApp && !painel->aplicar_->isEnabled(), "contas: comeca sem app e sem poder aplicar");
	QUrl aberta;
	for (Conta *c : contas->todas()) {
		QObject::disconnect(c, &Conta::abrir, painel, nullptr); // nenhum navegador abre no teste
		QObject::connect(c, &Conta::abrir, [&](const QUrl &u) { aberta = u; });
	}

	// Twitch, por codigo
	Conta &t = contas->twitch, &k = contas->kick, &y = contas->youtube;
	enderecos().twitchApp = "embutido";
	t.carregar({});
	conferir(t.estado() == Conta::Estado::Desligada && t.config().app == "embutido", "twitch: sem app proprio, usa o do plugin");
	t.carregar({"proprio", "", "", "", ""});
	conferir(t.config().app == "proprio", "twitch: app proprio tem preferencia");
	enderecos().twitchAppAntigo = "antigo";
	t.carregar({"antigo", "", "renovar-antigo", "canal", "1"});
	conferir(t.config().app == "embutido" && t.config().renovar.isEmpty() && t.estado() == Conta::Estado::Desligada, "twitch: app antigo do plugin da lugar ao novo");
	enderecos().twitchApp.clear();
	t.definirApp("errado", "");
	t.autorizar();
	conferir(ate([&] { return t.estado() == Conta::Estado::Desligada; }) && t.erro() == "Conta.AppRecusado", "twitch: app errado avisado");
	t.definirApp("appt", "");
	t.autorizar();
	ate([&] { return !t.codigo().isEmpty(); });
	conferir(t.codigo() == "ABCD" && aberta.host() == "www.twitch.tv", "twitch: mostra o codigo e abre o site");
	conferir(ate([&] { return t.estado() == Conta::Estado::Ligada; }) && t.config().nome == "canal_t" && t.config().id == "77", "twitch: espera a confirmacao e identifica o canal");
	conferir(ate([&] { return painel->titulo_->text() == "antigo"; }) && painel->categoria_->text() == "Escape from Tarkov", "painel: comeca com o que esta na Twitch");

	// Kick e Google, pela volta do navegador
	auto navegador = [&](const char *extra, bool estadoCerto) {
		const QUrlQuery q(aberta);
		auto v = [&](const char *n) { return q.queryItemValue(n, QUrl::FullyDecoded); };
		controle(QJsonDocument(QJsonObject{{"desafio", v("code_challenge")}}).toJson());
		int codigo = 0;
		pedir(v("redirect_uri") + "?" + extra + "&state=" + (estadoCerto ? v("state") : QString("outro")), QByteArray(), &codigo);
		return codigo;
	};
	k.definirApp("appk", "segredo&=+");
	k.autorizar();
	conferir(QUrlQuery(aberta).queryItemValue("scope", QUrl::FullyDecoded) == "channel:read channel:write" && QUrlQuery(aberta).queryItemValue("redirect_uri", QUrl::FullyDecoded) == RETORNO_KICK, "kick: pede so ler e atualizar o canal");
	conferir(navegador("code=intruso", false) == 404 && k.estado() == Conta::Estado::Autorizando, "kick: volta que nao e nossa e ignorada");
	conferir(navegador("error=access_denied", true) == 200 && ate([&] { return k.estado() == Conta::Estado::Desligada; }) && k.erro() == "Conta.NaoAutorizada", "kick: recusa no navegador avisada");
	k.autorizar();
	conferir(navegador("code=co%2Fd%2Bi%3Dgo", true) == 200 && ate([&] { return k.estado() == Conta::Estado::Ligada; }) && k.config().nome == "canal-k", "kick: autoriza, com a prova conferida");
	int fechado = -1;
	pedir(RETORNO_KICK, QByteArray(), &fechado);
	conferir(fechado == -1, "kick: servidor de volta fecha depois de usado");
	y.definirApp("appy", "segredo&=+");
	y.autorizar();
	y.cancelar();
	conferir(y.estado() == Conta::Estado::Desligada, "google: cancelar");
	y.autorizar();
	navegador("code=co%2Fd%2Bi%3Dgo", true);
	conferir(ate([&] { return y.estado() == Conta::Estado::Ligada; }) && y.config().nome == QString::fromUtf8("Canal Y ção"), "google: autoriza e identifica");

	// O que ficou no disco
	auto disco = [&] {
		QFile f(QDir(pasta).filePath("squelch-panel-contas.json"));
		return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
	};
	const QByteArray gravado = disco();
	conferir(gravado.contains("appk") && !gravado.contains("segredo&") && !gravado.contains("renovar1") && !gravado.contains("acesso"), "disco: segredo e autorizacao so cifrados");

	// Token vencido: cinco pedidos juntos, uma renovacao so
	int antes = controle(R"({"vencer":true})").value("renovacoes").toInt(), bons = 0, volta = 0;
	for (int i = 0; i < 5; i++)
		t.chamar("GET", enderecos().twitchApi + "/users", [&](int c, const QByteArray &) { volta++; bons += c == 200; });
	ate([&] { return volta == 5; });
	conferir(bons == 5 && controle("{}").value("renovacoes").toInt() == antes + 1, "token vencido: renova uma vez e repete os pedidos");

	// Reabrir o OBS
	evento(OBS_FRONTEND_EVENT_PROFILE_CHANGED);
	bons = 0;
	for (Conta *c : contas->todas())
		c->comToken([&](const QByteArray &tk) { bons += !tk.isEmpty(); });
	conferir(ate([&] { return bons == 3; }) && k.config().nome == "canal-k", "reabrir: as tres contas voltam sozinhas");

	// Aplicar em todas
	QFile destinos(QDir(pasta).filePath("squelch-panel.json"));
	auto comChave = [&](const QString &chave) { salvarDestinos({{"YouTube", "rtmps://a.rtmps.youtube.com:443/live2", chave, 2, false}}); };
	auto aplicar = [&] {
		painel->aplicar();
		ate([&] { return !painel->enviando_[0] && !painel->enviando_[1] && !painel->enviando_[2]; });
	};
	comChave("chave-errada");
	painel->titulo_->setText(QString::fromUtf8("Raid <1> & ção \"ok\""));
	painel->categoria_->setText("escape from tarkov");
	aplicar();
	QJsonObject e = controle("{}");
	conferir(e.value("twitch").toObject().value("title").toString() == QString::fromUtf8("Raid <1> & ção \"ok\"") && e.value("twitch").toObject().value("game_id") == "491931", "twitch: titulo e categoria certa entre parecidas");
	conferir(e.value("kick").toObject().value("stream_title").toString().startsWith("Raid") && e.value("kick").toObject().value("category_id").toInt() == 491931, "kick: titulo e categoria como numero");
	conferir(painel->resultado_[2] == "Info.SemChaveYouTube" && e.value("lives").toObject().isEmpty(), "youtube: sem a chave certa nao mexe em nada");

	comChave("chave-y");
	QImage(1280, 720, QImage::Format_RGB32).save(QDir(pasta).filePath("capa.png"));
	painel->config_.capa = QDir(pasta).filePath("capa.png");
	aplicar();
	e = controle("{}");
	QJsonObject v = e.value("videos").toObject().value("nova0").toObject();
	conferir(painel->resultado_[2].startsWith("Info.CriadaPrivada") && v.value("status").toObject().value("privacyStatus") == "private" && v.value("snippet").toObject().value("title").toString() == QString::fromUtf8("Raid 1 & ção \"ok\""), "youtube: cria a live, privada por seguranca");
	conferir(e.value("lives").toObject().value("nova0").toObject().value("contentDetails").toObject().value("boundStreamId") == "s1" && e.value("capas").toArray().size() == 1 && e.value("capas").toArray().at(0).toArray().at(1) == "image/png", "youtube: liga na chave certa e envia a thumbnail");

	painel->titulo_->setText("Outro titulo");
	painel->privacidade_->setCurrentIndex(1);
	conferir(v.value("snippet").toObject().value("categoryId") == "20", "youtube: categoria automatica e jogos");
	painel->categoriaYouTube_->setCurrentIndex(3);
	aplicar();
	conferir(controle("{}").value("videos").toObject().value("nova0").toObject().value("snippet").toObject().value("categoryId") == "24" && lerInfo().categoriaYouTube == "24", "youtube: categoria escolhida vai e fica guardada");
	painel->categoriaYouTube_->setCurrentIndex(0);
	e = controle("{}");
	v = e.value("videos").toObject().value("nova0").toObject();
	conferir(e.value("lives").toObject().size() == 1 && v.value("snippet").toObject().value("title") == "Outro titulo" && v.value("snippet").toObject().value("tags").toArray().size() == 1, "youtube: usa a live preparada e mantem as etiquetas");
	conferir(v.value("status").toObject().value("privacyStatus") == "public" && v.value("status").toObject().value("embeddable").toBool() && v.value("status").toObject().value("publicStatsViewable").toBool() && e.value("capas").toArray().size() == 1, "youtube: muda so a privacidade; mesma thumbnail nao vai de novo");

	painel->categoria_->setText("Squad");
	aplicar();
	conferir(painel->resultado_[0].startsWith("Info.Aplicada") && painel->resultado_[1] == "Info.SemCategoria" && controle("{}").value("kick").toObject().value("stream_title") == "Outro titulo", "kick: categoria que nao existe la e avisada, titulo muda");
	using Jogo = PainelInfo::Jogo;
	auto conferiu = [&](Jogo a, Jogo b) { return ate([&] { return painel->jogoEstado_[0] == a && painel->jogoEstado_[1] == b; }); };
	conferir(conferiu(Jogo::Achou, Jogo::NaoAchou) && painel->jogoAchado_[0] == "Squad" && painel->parecidosKick_ == QStringList{"Squad: Kick"} && painel->form_->isRowVisible(painel->naKick_), "jogo: achado na Twitch; na Kick oferece o parecido");
	painel->naKick_->setCurrentIndex(1);
	painel->escolherNaKick(1);
	conferir(conferiu(Jogo::Achou, Jogo::Achou) && painel->jogoAchado_[1] == "Squad: Kick" && lerInfo().naKick("squad") == "Squad: Kick", "jogo: o nome escolhido para a Kick fica guardado");
	aplicar();
	e = controle("{}");
	conferir(painel->resultado_[1].startsWith("Info.Aplicada") && e.value("kick").toObject().value("category_id").toInt() == 21 && e.value("twitch").toObject().value("game_id") == "9", "jogo: cada plataforma recebe o seu");
	painel->show();
	esperar(200);
	painel->grab().save(QDir(pasta).filePath("painel-jogo.png"));
	painel->escolherNaKick(0);
	conferir(conferiu(Jogo::Achou, Jogo::NaoAchou) && lerInfo().jogosKick.isEmpty(), "jogo: escolher outro esquece o anterior");
	painel->categoria_->setText("Counter-Strike");
	conferir(ate([&] { return painel->parecidosKick_ == QStringList{"Counter Strike"}; }), "jogo: nome escrito diferente e achado por uma palavra");
	painel->categoria_->setText("jogo que nao existe");
	conferir(ate([&] { return painel->jogo_->text().count("Info.Jogo.NaoAchei") == 2; }) && !painel->form_->isRowVisible(painel->naKick_), "jogo: inexistente avisado nas duas");
	controle(R"({"erro":{"/kapi/v2/categories":[500,"x"]}})");
	painel->categoria_->setText("Squad");
	conferir(conferiu(Jogo::Achou, Jogo::SemResposta), "jogo: plataforma sem resposta avisada");
	controle(R"({"erro":{}})");
	painel->categoria_->setText("Escape from Tarkov");
	conferir(ate([&] { const Ficha *a = painel->ficha(0, "Escape from Tarkov"), *b = painel->ficha(1, "escape from tarkov"); return a && b && !a->capa.isNull() && !b->capa.isNull() && a->publico == 38400 && a->parcial && b->publico == 1240 && !b->parcial; }), "ficha: capa e publico das duas plataformas");
	conferir(conferiu(Jogo::Achou, Jogo::Achou) && painel->capaJogo_->isVisibleTo(painel) && painel->jogo_->text().contains("YouTube: Info.CatYouTube.20"), "ficha: capa no painel e categoria do YouTube junto");
	const int antesFicha = controle("{}").value("pedidos").toArray().size();
	painel->categoria_->setText("Squad");
	conferir(ate([&] { const Ficha *a = painel->ficha(0, "Squad"); return a && a->publico == 15 && a->capaPedida; }) && conferiu(Jogo::Achou, Jogo::NaoAchou), "ficha: publico pequeno");
	esperar(200);
	conferir(painel->ficha(0, "Squad")->capa.isNull() && !painel->capaJogo_->isVisibleTo(painel), "ficha: capa estragada e ignorada");
	painel->categoria_->setText("Escape from Tarkov");
	conferir(conferiu(Jogo::Achou, Jogo::Achou) && controle("{}").value("pedidos").toArray().size() - antesFicha < 16, "ficha: jogo repetido nao baixa tudo de novo");
	painel->show();
	painel->categoria_->setFocus();
	painel->activateWindow();
	painel->categoria_->setText("escape");
	painel->sugerir();
	ate([&] { return painel->sugestoes_->popup()->isVisible(); }, 2500);
	esperar(300);
	painel->sugestoes_->popup()->grab().save(QDir(pasta).filePath("lista-jogos.png"));
	conferir(!painel->sugestoes_->popup()->isVisible() || painel->ficha(0, "Escape from Tarkov: Arena"), "ficha: a lista busca os dados de cada jogo");
	painel->sugestoes_->popup()->hide();
	painel->categoria_->clear();
	conferir(conferiu(Jogo::Nada, Jogo::Nada) && !painel->form_->isRowVisible(painel->quadroJogo_), "jogo: sem categoria, nada aparece");
	painel->categoria_->setText("Squad");
	controle(R"({"erro":{"/yt/videos":[403,"quotaExceeded"]}})");
	aplicar();
	conferir(painel->resultado_[2] == "Info.Cota", "youtube: cota avisada");
	controle(R"({"erro":{"/yt/up/thumbnails/set":[403,"forbidden"]}})");
	*painel->capaEnviada_ = "";
	aplicar();
	conferir(painel->resultado_[2] == "Info.CapaRecusada", "youtube: thumbnail recusada avisada");
	controle(R"({"erro":{}})");
	painel->show();
	esperar(200);
	painel->grab().save(QDir(pasta).filePath("painel-info.png"));

	// Chat do YouTube
	QJsonObject lives = controle("{}").value("lives").toObject(), nova = lives.value("nova0").toObject(), sn = nova.value("snippet").toObject();
	sn.insert("liveChatId", "sala");
	nova.insert("snippet", sn);
	nova.insert("quando", "active");
	lives.insert("nova0", nova);
	controle(QJsonDocument(QJsonObject{{"lives", lives}}).toJson());
	{
		ChatYouTube c(&y, nullptr);
		c.transmitindo = [] { return noAr; };
		QStringList textos, apagadas, autores;
		int eventos = 0;
		bool mod = false;
		QObject::connect(&c, &Chat::mensagem, [&](const Mensagem &m) { textos << m.texto; eventos += m.evento; mod |= m.mod && m.autor == "Pessoam2"; });
		QObject::connect(&c, &Chat::apagada, [&](Plataforma, const QString &i) { apagadas << i; });
		QObject::connect(&c, &Chat::autorApagado, [&](Plataforma, const QString &i) { autores << i; });
		noAr = true;
		c.ligar("conta");
		conferir(ate([&] { return textos.size() >= 2; }) && textos.mid(0, 2) == QStringList{QString::fromUtf8("primeira } { \"aspas\" \\ ção"), "segunda"} && mod && c.estado() == Chat::Estado::Ligado, "chat youtube: le aos poucos, sem o historico antigo");
		conferir(ate([&] { return textos.size() >= 4; }, 18000) && textos.value(2) == "depois de p1-1" && eventos == 1 && apagadas == QStringList{"m1"} && autores == QStringList{"UCm2"}, "chat youtube: continua de onde parou; apoio e exclusoes");
		conferir(controle("{}").value("leituras").toInt() == 2, "chat youtube: respeita o intervalo que poupa a cota");
		c.desligar();
		noAr = false;
		controle(R"({"cota":true})");
		c.ligar("conta");
		conferir(ate([&] { return c.estado() == Chat::Estado::SemCota; }), "chat youtube: cota acabada para e avisa");
		controle(R"({"cota":false,"lives":{}})");
		c.ligar("conta");
		conferir(ate([&] { return c.estado() == Chat::Estado::Desligado; }), "chat youtube: sem live e sem transmissao, desliga");
		controle(QJsonDocument(QJsonObject{{"lives", lives}}).toJson());
		for (int i = 0; i < 60; i++) {
			c.ligar("conta");
			esperar(i % 9 * 4);
			c.desligar();
		}
		conferir(true, "chat youtube: 60 ligadas e desligadas sem travar");
	}

	// App cadastrado como Confidencial
	controle(R"({"confidencial":true,"vencer":true})");
	int resposta = -1;
	t.chamar("GET", enderecos().twitchApi + "/users", [&](int c, const QByteArray &) { resposta = c; });
	conferir(ate([&] { return resposta == 401; }) && t.erro() == "Conta.Confidencial", "twitch: app Confidencial e explicado");
	controle(R"({"confidencial":false,"pendente":0})");
	t.autorizar();
	conferir(ate([&] { return t.estado() == Conta::Estado::Ligada; }), "twitch: autoriza de novo depois disso");

	// Autorizacao retirada pela pessoa no site
	controle(R"({"revogar":true})");
	int codigo = -1;
	t.chamar("GET", enderecos().twitchApi + "/users", [&](int c, const QByteArray &) { codigo = c; });
	conferir(ate([&] { return codigo == 401; }) && t.estado() == Conta::Estado::Vencida, "autorizacao retirada: pede para autorizar de novo");
	k.desligar();
	conferir(ate([&] { return controle("{}").value("revogados").toInt() == 1; }) && k.config().renovar.isEmpty() && k.config().app == "appk", "desligar: avisa a plataforma e esquece a conta");

	// Fechar o OBS no meio de uma autorizacao e de pedidos
	k.autorizar();
	for (int i = 0; i < 5; i++)
		y.chamar("GET", enderecos().youtubeApi + "/channels", [&](int, const QByteArray &) { codigo = 999; });
	evento(OBS_FRONTEND_EVENT_EXIT);
	contas->encerrar();
	Conexao::encerrarTudo();
	esperar(300);
	conferir(codigo != 999 && ouvintes.isEmpty(), "fechar no meio: nenhuma resposta chega depois");
	delete painel;
	delete contas;
	return 0;
}
