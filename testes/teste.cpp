// Testes fora do OBS: leitura das mensagens, conexoes que caem e desenho do chat transparente.
// Uso: teste.exe <porta do servidor local> <pasta para as imagens>
#include <QApplication>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QTimer>
#include <cstdio>
#include "../src/chat.hpp"
#include "../src/sobreposicao.hpp"
#include "../src/painelchat.hpp"
#include "../src/contas.hpp"
#include <QPushButton>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextEdit>

extern "C" const char *obs_module_text(const char *c)
{
	return c;
}

static int falhas = 0;
void conferir(bool certo, const char *nome)
{
	printf("%s %s\n", certo ? "ok    " : "FALHOU", nome);
	fflush(stdout);
	if (!certo)
		falhas++;
}

void esperar(int ms)
{
	QEventLoop l;
	QTimer::singleShot(ms, &l, &QEventLoop::quit);
	l.exec();
}

struct Twitch : ChatTwitch {
	using ChatTwitch::ChatTwitch;
	using ChatTwitch::aoTexto;
	using ChatTwitch::normalizar;
	using Chat::canal_;
};
struct Kick : ChatKick {
	using ChatKick::ChatKick;
	using ChatKick::aoTexto;
	using ChatKick::normalizar;
};

int testarContas(const QString &porta, const QString &pasta);

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	if (argc > 3 && QByteArray(argv[1]) == "contas") { // a outra metade, que pode rodar ao mesmo tempo
		testarContas(argv[2], argv[3]);
		printf("%d falhas\n", falhas);
		return falhas;
	}
	const QString porta = argc > 1 ? argv[1] : "0", pasta = argc > 2 ? argv[2] : ".";
	QList<Mensagem> ms;
	QStringList apagadas, autores;
	int limpos = 0;
	auto ouvir = [&](Chat &c) {
		QObject::connect(&c, &Chat::mensagem, [&](const Mensagem &m) { ms << m; });
		QObject::connect(&c, &Chat::apagada, [&](Plataforma, const QString &i) { apagadas << i; });
		QObject::connect(&c, &Chat::autorApagado, [&](Plataforma, const QString &i) { autores << i; });
		QObject::connect(&c, &Chat::limpo, [&](Plataforma) { limpos++; });
	};

	Twitch t(nullptr);
	ouvir(t);
	t.canal_ = "canal";
	t.aoTexto("@badges=broadcaster/1,subscriber/3;color=#0000FF;display-name=Fulano;id=a1;mod=0 :fulano!fulano@fulano.tmi.twitch.tv PRIVMSG #canal :ola : tudo bem? :)\r\n"
		  "@badges=moderator/1;color=;display-name=;id=a2;mod=1 :beltrano!b@b PRIVMSG #canal :\x01" "ACTION acena\x01\r\n");
	conferir(ms.size() == 2, "twitch: duas mensagens no mesmo pacote");
	conferir(ms.size() == 2 && ms[0].autor == "Fulano" && ms[0].dono && !ms[0].mod && ms[0].texto == "ola : tudo bem? :)" && ms[0].id == "a1", "twitch: autor, selo e texto com dois pontos");
	conferir(ms.size() == 2 && ms[1].autor == "beltrano" && ms[1].mod && ms[1].texto == "acena" && !ms[1].cor.isValid(), "twitch: /me, sem nome de exibicao e sem cor");
	ms.clear();
	t.aoTexto("@display-name=Ana;login=ana;id=b1;system-msg=Ana\\sassinou\\s3\\smeses\\:\\sboa :tmi.twitch.tv USERNOTICE #canal :valeu\r\n");
	conferir(ms.size() == 2 && ms[0].evento && ms[0].texto == "Ana assinou 3 meses; boa" && !ms[1].evento && ms[1].texto == "valeu", "twitch: inscricao com mensagem");
	t.aoTexto("@login=x;target-msg-id=a1 :tmi.twitch.tv CLEARMSG #canal :ola\r\n@ban-duration=600 :tmi.twitch.tv CLEARCHAT #canal :fulano\r\n:tmi.twitch.tv CLEARCHAT #canal\r\n");
	conferir(apagadas == QStringList{"a1"} && autores == QStringList{"fulano"} && limpos == 1, "twitch: apagar mensagem, autor e tudo");
	ms.clear();
	t.aoTexto("@;=;;a=\\ :\r\n@\r\n:\r\n \r\n@a=b\r\n:x!y PRIVMSG\r\n");
	t.aoTexto(QByteArray("@display-name=X;id=c :x!x PRIVMSG #canal :") + QString::fromUtf8("a\u202Eb\u0007c").toUtf8() + QByteArray(5000, 'z') + "\r\n");
	conferir(ms.size() == 1 && ms[0].texto.startsWith("abcz") && ms[0].texto.size() == 501, "twitch: lixo nao derruba; texto limpo e cortado");
	conferir(t.normalizar("https://www.twitch.tv/Meu_Canal?x=1") == "meu_canal" && t.normalizar("@Canal_1") == "canal_1" && t.normalizar("a b").isEmpty() && t.normalizar("x\r\nJOIN #y").isEmpty(), "twitch: nome do canal");

	Kick k(nullptr);
	ouvir(k);
	ms.clear();
	apagadas.clear();
	autores.clear();
	limpos = 0;
	k.aoTexto(R"({"event":"App\\Events\\ChatMessageEvent","data":"{\"id\":\"k1\",\"content\":\"boa [emote:37226:KEKW] demais\",\"type\":\"message\",\"sender\":{\"username\":\"Ciclano\",\"slug\":\"ciclano\",\"identity\":{\"color\":\"#75FD46\",\"badges\":[{\"type\":\"moderator\"}]}}}","channel":"chatrooms.1.v2"})");
	conferir(ms.size() == 1 && ms[0].texto == "boa KEKW demais" && ms[0].mod && ms[0].cor == QColor("#75FD46") && ms[0].usuario == "ciclano", "kick: mensagem com emote e selo");
	k.aoTexto(R"({"event":"App\\Events\\MessageDeletedEvent","data":"{\"message\":{\"id\":\"k1\"}}"})");
	k.aoTexto(R"({"event":"App\\Events\\UserBannedEvent","data":"{\"user\":{\"slug\":\"ciclano\"}}"})");
	k.aoTexto(R"({"event":"App\\Events\\ChatroomClearEvent","data":"{}"})");
	conferir(apagadas == QStringList{"k1"} && autores == QStringList{"ciclano"} && limpos == 1, "kick: apagar mensagem, autor e tudo");
	k.aoTexto("nao e json");
	k.aoTexto(R"({"event":5,"data":[1]})");
	conferir(k.normalizar("https://kick.com/Meu_Canal") == "meu-canal" && k.normalizar("../x").isEmpty(), "kick: nome do canal; lixo nao derruba");

	// Conexoes, contra um servidor local
	const QUrl url("ws://127.0.0.1:" + porta + "/eco"), corta("ws://127.0.0.1:" + porta + "/corta");
	{
		Conexao c;
		QByteArrayList ditos;
		int abertas = 0, quedas = 0;
		QObject::connect(&c, &Conexao::aberta, [&] { abertas++; for (int i = 0; i < 50; i++) c.enviar("m" + QByteArray::number(i)); c.enviar(QByteArray(100000, 'g')); });
		QObject::connect(&c, &Conexao::texto, [&](const QByteArray &d) { ditos << d; });
		QObject::connect(&c, &Conexao::caiu, [&](const QString &) { quedas++; });
		c.abrirSocket(url);
		esperar(1500);
		conferir(abertas == 1 && ditos.size() == 51 && ditos.value(49) == "m49" && ditos.value(50).size() == 100000 && quedas == 0, "socket: 50 mensagens em ordem e uma de 100 KB");
		c.abrirSocket(corta);
		esperar(1000);
		conferir(quedas == 1, "socket: queda brusca avisada uma vez");
		c.abrirSocket(QUrl("ws://127.0.0.1:1/x"));
		esperar(4000);
		conferir(quedas == 2, "socket: servidor ausente avisado");
	}
	{
		int depois = 0;
		for (int i = 0; i < 300; i++) {
			Conexao c;
			QObject::connect(&c, &Conexao::texto, [&] { depois++; });
			QObject::connect(&c, &Conexao::aberta, [&] { c.enviar("oi"); });
			c.abrirSocket(i % 3 ? url : corta);
			if (i % 4)
				esperar(i % 13);
		}
		conferir(true, "socket: 300 fechamentos em momentos diferentes sem travar");
	}
	QElapsedTimer relogio;
	relogio.start();
	Conexao::encerrarTudo();
	printf("       encerrar levou %lld ms\n", relogio.elapsed());
	conferir(relogio.elapsed() < 1500, "socket: nada fica pendurado ao fechar");

	// Desenho
	Sobreposicao s(nullptr);
	ConfigSobre cs;
	cs.area = QRect(0, 0, 420, 420);
	cs.ligado = true;
	s.configurar(cs);
	auto dizer = [&](Plataforma p, const char *a, const char *x, const char *cor, bool ev = false) {
		Mensagem m;
		m.plataforma = p;
		m.autor = QString::fromUtf8(a);
		m.usuario = m.autor.toLower();
		m.texto = QString::fromUtf8(x);
		m.cor = QColor(cor);
		m.evento = ev;
		s.adicionar(m);
	};
	auto foto = [&](const QString &nome, int espera = 900) {
		esperar(espera);
		QImage i(420, 420, QImage::Format_ARGB32_Premultiplied);
		QPainter p(&i);
		QLinearGradient g(0, 0, 420, 420);
		g.setColorAt(0, QColor(60, 70, 50));
		g.setColorAt(1, QColor(215, 215, 200));
		p.fillRect(i.rect(), g);
		s.render(&p, QPoint(), QRegion(), QWidget::DrawChildren);
		p.end();
		i.save(pasta + "/" + nome);
	};
	dizer(Plataforma::Twitch, "Fulano", "primeira mensagem", "#0000FF");
	dizer(Plataforma::Kick, "Ciclano", "segunda, um pouco mais comprida para quebrar a linha e ver o recuo do texto", "#75FD46");
	dizer(Plataforma::YouTube, "Beltrana", "terceira 😀 com acentuação", "#FFB000");
	dizer(Plataforma::Twitch, "", "Ana assinou por 3 meses", "", true);
	foto("poucas.png");
	for (int i = 0; i < 25; i++)
		dizer(i % 2 ? Plataforma::Kick : Plataforma::Twitch, "Pessoa", ("mensagem " + QByteArray::number(i)).constData(), "#FF7F50");
	foto("muitas.png");
	s.apagarAutor(Plataforma::Kick, "pessoa");
	foto("apagadas.png");
	// Mouse
	cs.ligado = true;
	cs.area = QRect(100, 100, 420, 420);
	s.configurar(cs);
	QRect salva;
	QObject::connect(&s, &Sobreposicao::posicionada, [&](QRect a) { salva = a; });
	auto mouse = [&](QEvent::Type tipo, QPoint local, QPoint tela) {
		QMouseEvent e(tipo, local, tela, tipo == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(&s, &e);
	};
	mouse(QEvent::MouseButtonPress, {50, 50}, {150, 150});
	mouse(QEvent::MouseMove, {50, 50}, {250, 250});
	conferir(s.geometry() == QRect(100, 100, 420, 420), "transparente: parado quando o mouse esta desligado");
	s.mover(true);
	mouse(QEvent::MouseButtonPress, {50, 50}, {150, 150});
	mouse(QEvent::MouseMove, {50, 50}, {190, 130});
	mouse(QEvent::MouseButtonRelease, {50, 50}, {190, 130});
	conferir(s.geometry() == QRect(140, 80, 420, 420), "transparente: arrastar move");
	mouse(QEvent::MouseButtonPress, {415, 415}, {555, 495});
	mouse(QEvent::MouseMove, {415, 415}, {605, 395});
	mouse(QEvent::MouseButtonRelease, {415, 415}, {605, 395});
	conferir(s.geometry() == QRect(140, 80, 470, 320), "transparente: puxar o canto redimensiona");
	s.mover(false);
	conferir(salva == QRect(140, 80, 470, 320) && s.isVisible(), "transparente: posicao salva ao desligar o mouse");
	cs.area = QRect(9000, 9000, 400, 300);
	s.configurar(cs);
	conferir(QGuiApplication::primaryScreen()->geometry().contains(s.geometry()), "transparente: volta para a tela se o monitor sumiu");
	// Quanto aparece, somando a opacidade de todos os pontos
	auto presenca = [&] {
		QImage i(s.size(), QImage::Format_ARGB32_Premultiplied);
		i.fill(Qt::transparent);
		s.render(&i, QPoint(), QRegion(), QWidget::DrawChildren);
		qint64 soma = 0;
		for (int y = 0; y < i.height(); y++)
			for (int k = 0; k < i.width(); k++)
				soma += qAlpha(i.pixel(k, y));
		return soma;
	};
	s.limpar();
	cs.area = QRect(0, 0, 420, 420);
	cs.sumir = 2;
	s.configurar(cs);
	dizer(Plataforma::Twitch, "Fulano", "vou me desvanecer", "#FF7F50");
	esperar(60);
	const qint64 entrando = presenca();
	esperar(900);
	const qint64 cheia = presenca();
	QList<qint64> medidas;
	for (int i = 0; i < 24; i++) {
		esperar(250);
		medidas << presenca();
	}
	bool desce = true;
	int meios = 0;
	for (int i = 1; i < medidas.size(); i++)
		desce = desce && medidas[i] <= medidas[i - 1] + cheia / 100;
	for (qint64 m : medidas)
		meios += m > cheia / 20 && m < cheia * 19 / 20;
	conferir(entrando > 0 && entrando < cheia, "transparente: entra aos poucos");
	conferir(desce && meios >= 8 && medidas.last() == 0, "transparente: se desvanece devagar ate sumir");
	printf("       etapas intermediarias vistas: %d em 6 s\n", meios);

	// Estilos, com a segunda imagem no meio do movimento
	cs.sumir = 0;
	cs.nome = {"Anton", 26, 400};
	cs.texto = {"Barlow", 18, 600};
	cs.contorno = 2;
	s.configurar(cs);
	dizer(Plataforma::Twitch, "Fulano", "nome em Anton 26, texto em Barlow 18", "#FF7F50");
	dizer(Plataforma::Kick, "Ciclano", "contorno de 2 px, duas linhas para ver o alinhamento do icone", "#75FD46");
	foto("estilo.png");
	for (int i = 0; i < 14; i++)
		dizer(i % 2 ? Plataforma::Kick : Plataforma::YouTube, "Pessoa", "enche a lista", "#40A0FF");
	foto("movendo.png", 120);
	foto("cheia.png");
	QElapsedTimer tempo;
	tempo.start();
	for (int i = 0; i < 200; i++)
		presenca();
	printf("       desenhar a lista cheia: %.2f ms (com a medicao)\n", tempo.nsecsElapsed() / 2e8);
	// Painel do OBS
	{
		Contas contas;
		PainelChat p(&contas);
		p.resize(280, 300);
		p.show();
		auto chega = [&](int n, const char *autor) {
			Mensagem m;
			m.id = QString::number(n);
			m.autor = autor;
			m.usuario = m.autor.toLower();
			m.texto = "texto " + m.id;
			p.chegou(m);
		};
		auto linha = [&](int n) { return p.texto_->document()->findBlockByNumber(n).text().mid(2); };
		for (int i = 0; i < 6; i++)
			chega(i, i % 2 ? "Impar" : "Par");
		conferir(linha(0) == "Impar: texto 5" && linha(5) == "Par: texto 0", "painel: a mais nova no alto");
		emit p.twitch_.apagada(Plataforma::Twitch, "2");
		conferir(linha(3) == "Chat.Removida" && linha(2) == "Impar: texto 3" && linha(4) == "Impar: texto 1", "painel: apaga so a mensagem certa");
		emit p.twitch_.autorApagado(Plataforma::Twitch, "impar");
		conferir(linha(0) == "Chat.Removida" && linha(1) == "Par: texto 4" && linha(4) == "Chat.Removida" && linha(5) == "Par: texto 0", "painel: apaga tudo de um autor");
		for (int i = 6; i < 900; i++)
			chega(i, "Fila");
		conferir(p.texto_->document()->blockCount() == 400 && linha(0) == "Fila: texto 899" && linha(399) == "Fila: texto 500", "painel: guarda as 400 mais novas");
		esperar(400);
		conferir(p.texto_->verticalScrollBar()->value() == 0 && !p.descer_->isVisible(), "painel: acompanha o alto");
		QScrollBar *b = p.texto_->verticalScrollBar();
		b->setValue(b->maximum() / 3);
		const QString vista = p.texto_->cursorForPosition(QPoint(40, 20)).block().text();
		chega(900, "Nova");
		chega(901, "Nova");
		esperar(300);
		conferir(p.texto_->cursorForPosition(QPoint(40, 20)).block().text() == vista && p.descer_->isVisible() && p.novas_ == 2, "painel: quem le as antigas nao e puxado");
		p.irParaTopo();
		esperar(300);
		conferir(b->value() == 0 && !p.descer_->isVisible() && linha(0) == "Nova: texto 901", "painel: botao volta para o alto");
	}
	printf("%d falhas\n", falhas);
	return falhas;
}
