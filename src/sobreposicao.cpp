#include "sobreposicao.hpp"
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QScreen>
#include <QTextLayout>
#include <obs-module.h>
#include <util/platform.h>
#define _USE_MATH_DEFINES
#include <algorithm>
#include <cmath>
#include <windows.h>

static constexpr int MAXIMO = 40, MARGEM = 10, CANTO = 22, FOLGA = 8;
static constexpr int ENTRAR = 260, EMPURRAR = 380, DESVANECER = 4000; // ms

static qint64 agora()
{
	return qint64(os_gettime_ns() / 1000000);
}

static QPainterPath desenho(Plataforma p) // em uma grade de 24 x 24
{
	auto forma = [](QPainterPath &c, std::initializer_list<QPointF> pontos) {
		c.addPolygon(QPolygonF(QList<QPointF>(pontos)));
		c.closeSubpath();
	};
	QPainterPath c;
	c.setFillRule(Qt::OddEvenFill);
	if (p == Plataforma::Twitch) {
		forma(c, {{6, 0}, {1.7, 4.3}, {1.7, 19.7}, {6.9, 19.7}, {6.9, 24}, {11.1, 19.7}, {14.6, 19.7}, {22.3, 12}, {22.3, 0}});
		forma(c, {{20.6, 11.1}, {17.1, 14.6}, {13.7, 14.6}, {10.7, 17.6}, {10.7, 14.6}, {6.9, 14.6}, {6.9, 1.7}, {20.6, 1.7}});
		c.addRect(11.6, 4.7, 1.7, 5.1);
		c.addRect(16.3, 4.7, 1.7, 5.1);
	} else if (p == Plataforma::Kick) {
		forma(c, {{1.3, 0}, {9.3, 0}, {9.3, 5.3}, {12, 5.3}, {12, 2.7}, {14.7, 2.7}, {14.7, 0}, {22.7, 0}, {22.7, 8},
			  {20, 8}, {20, 10.7}, {17.3, 10.7}, {17.3, 13.3}, {20, 13.3}, {20, 16}, {22.7, 16}, {22.7, 24}, {14.7, 24},
			  {14.7, 21.3}, {12, 21.3}, {12, 18.7}, {9.3, 18.7}, {9.3, 24}, {1.3, 24}});
	} else {
		c.addRoundedRect(QRectF(0, 3.5, 24, 17), 4.5, 4.5);
		forma(c, {{9.5, 8.4}, {15.8, 12}, {9.5, 15.6}});
	}
	return c;
}

void desenharIcone(QPainter &p, Plataforma plataforma, const QRectF &area, bool contorno)
{
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	p.translate(area.topLeft());
	p.scale(area.width() / 24, area.height() / 24);
	const QPainterPath c = desenho(plataforma);
	if (contorno)
		p.strokePath(c, QPen(QColor(0, 0, 0, 200), 3, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
	if (plataforma == Plataforma::YouTube)
		p.fillRect(QRectF(7, 6, 11, 12), Qt::white); // triangulo branco, pelo vao do desenho
	p.fillPath(c, corPlataforma(plataforma));
	p.restore();
}
QColor corPlataforma(Plataforma p)
{
	return p == Plataforma::Twitch ? QColor(0xA9, 0x70, 0xFF) : p == Plataforma::Kick ? QColor(0x53, 0xFC, 0x18) : QColor(0xE6, 0x21, 0x17);
}

QColor corLegivel(QColor cor, const QColor &fundo)
{
	const bool escuro = fundo.lightness() < 128;
	if (!cor.isValid())
		return escuro ? QColor(0xD0, 0xD0, 0xD0) : QColor(0x40, 0x40, 0x40);
	// qGray pesa os canais como o olho: azul puro conta como escuro
	for (int i = 0; i < 12 && (escuro ? qGray(cor.rgb()) < 130 : qGray(cor.rgb()) > 120); i++)
		cor = escuro ? QColor((cor.red() * 4 + 255) / 5, (cor.green() * 4 + 255) / 5, (cor.blue() * 4 + 255) / 5)
			     : cor.darker(118);
	return cor;
}

static QFont montarFonte(const EstiloTexto &e)
{
	QFont f(e.fonte);
	f.setPixelSize(e.tamanho);
	f.setWeight(QFont::Weight(e.peso));
	return f;
}

QPixmap desenharMensagem(const Mensagem &m, const ConfigSobre &c, int largura, qreal dpr, qreal &altura)
{
	const QFont nome = montarFonte(c.nome), corpo = montarFonte(c.texto);
	const int maior = qMax(c.nome.tamanho, c.texto.tamanho);
	const qreal icone = maior * 0.95, recuo = icone + maior * 0.45;

	const QString autor = m.evento ? QString() : m.autor + ": ";
	QTextLayout::FormatRange fa, ft, sombra;
	fa.start = 0;
	fa.length = int(autor.size());
	fa.format.setFont(nome);
	fa.format.setForeground(corLegivel(m.cor, Qt::black));
	ft.start = fa.length;
	ft.length = int(m.texto.size());
	ft.format.setFont(m.evento ? nome : corpo);
	ft.format.setForeground(Qt::white);

	QTextLayout texto(autor + m.texto, corpo);
	texto.setFormats({fa, ft});
	QTextOption opcao;
	opcao.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
	texto.setTextOption(opcao);
	texto.beginLayout();
	altura = 0;
	for (QTextLine l = texto.createLine(); l.isValid(); l = texto.createLine()) {
		l.setLineWidth(qMax<qreal>(40, largura - 2 * MARGEM - recuo));
		l.setPosition(QPointF(0, altura));
		altura += l.height();
	}
	texto.endLayout();

	QPixmap imagem(QSize(largura, int(altura) + 2 * FOLGA) * dpr);
	imagem.setDevicePixelRatio(dpr);
	imagem.fill(Qt::transparent);
	QPainter p(&imagem);
	p.setRenderHint(QPainter::Antialiasing);
	const QTextLine primeira = texto.lineAt(0);
	// Alinha o icone com as letras maiusculas da primeira linha
	const qreal meio = primeira.ascent() - QFontMetricsF(maior == c.nome.tamanho ? nome : corpo).capHeight() / 2;
	desenharIcone(p, m.plataforma, QRectF(MARGEM + 1, FOLGA + meio - icone / 2, icone, icone), c.contorno > 0);
	// Contorno escuro para ler sobre qualquer imagem do jogo
	const QPointF onde(MARGEM + recuo, FOLGA);
	sombra.start = 0;
	sombra.length = int(texto.text().size());
	sombra.format.setForeground(Qt::black);
	for (int r = 1; r <= c.contorno; r++)
		for (int a = 0; a < 8 + 4 * (r > 2); a++) {
			const qreal g = a * 2 * M_PI / (8 + 4 * (r > 2));
			texto.draw(&p, onde + QPointF(r * std::cos(g), r * std::sin(g)), {sombra});
		}
	texto.draw(&p, onde);
	return imagem;
}
Sobreposicao::Sobreposicao(QWidget *pai) : QWidget(pai, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput)
{
	setAttribute(Qt::WA_TranslucentBackground);
	setAttribute(Qt::WA_ShowWithoutActivating);
	setWindowTitle("Squelch Panel Chat");
	connect(&relogio_, &QTimer::timeout, this, &Sobreposicao::acordar);
	connect(&quadros_, &QTimer::timeout, this, &Sobreposicao::passo);
	quadros_.setTimerType(Qt::PreciseTimer);
	quadros_.setInterval(16);
	relogio_.setInterval(1000);
}

void Sobreposicao::configurar(const ConfigSobre &c)
{
	config_ = c;
	QRect a = c.area;
	// Monitor trocado ou desligado: volta para dentro da tela
	const QScreen *tela = QGuiApplication::screenAt(a.center());
	if (!tela)
		tela = QGuiApplication::primaryScreen();
	const QRect t = tela->geometry();
	a.setSize(a.size().expandedTo(QSize(200, 120)).boundedTo(t.size()));
	a.moveLeft(qBound(t.left(), a.left(), t.right() - a.width() + 1));
	a.moveTop(qBound(t.top(), a.top(), t.bottom() - a.height() + 1));
	setGeometry(a);
	setVisible(c.ligado);
	if (!c.ligado) {
		relogio_.stop();
		quadros_.stop();
		itens_.clear();
		return;
	}
	relogio_.start();
	refazer();
}

void Sobreposicao::showEvent(QShowEvent *e)
{
	QWidget::showEvent(e);
	// 0x11 = WDA_EXCLUDEFROMCAPTURE: a janela existe no monitor, mas nao nas capturas de tela
	if (!SetWindowDisplayAffinity(reinterpret_cast<HWND>(winId()), 0x11))
		blog(LOG_WARNING, "[squelch-panel] o Windows nao escondeu o chat transparente das capturas (erro %lu)", GetLastError());
}

void Sobreposicao::mover(bool sim)
{
	if (movendo_ == sim)
		return;
	movendo_ = sim;
	for (Item &i : itens_)
		if (sim && !i.empurrada)
			i.saida = 0;
	arrastando_ = false;
	const bool visivel = isVisible();
	setWindowFlag(Qt::WindowTransparentForInput, !sim); // esconde a janela; mostra de novo abaixo
	if (visivel)
		show();
	if (!sim) {
		unsetCursor();
		config_.area = geometry();
		emit posicionada(geometry());
	}
	update();
	acordar();
}

void Sobreposicao::adicionar(const Mensagem &m)
{
	Item i;
	i.m = m;
	i.chegou = agora();
	itens_.append(i);
	while (itens_.size() > MAXIMO)
		itens_.removeFirst();
	acordar();
}

void Sobreposicao::apagar(Plataforma p, const QString &id)
{
	if (!id.isEmpty() && itens_.removeIf([&](const Item &i) { return i.m.plataforma == p && i.m.id == id; }))
		acordar();
}

void Sobreposicao::apagarAutor(Plataforma p, const QString &usuario)
{
	if (!usuario.isEmpty() && itens_.removeIf([&](const Item &i) { return i.m.plataforma == p && i.m.usuario == usuario; }))
		acordar();
}

void Sobreposicao::limpar()
{
	itens_.clear();
	acordar();
}

void Sobreposicao::limpar(Plataforma p)
{
	if (itens_.removeIf([&](const Item &i) { return i.m.plataforma == p; }))
		acordar();
}

void Sobreposicao::resizeEvent(QResizeEvent *e)
{
	QWidget::resizeEvent(e);
	refazer();
}

void Sobreposicao::refazer()
{
	for (Item &i : itens_)
		i.imagem = QPixmap();
	acordar();
}

void Sobreposicao::acordar()
{
	if (quadros_.isActive())
		return;
	ultimo_ = agora();
	quadros_.start();
	passo();
}

// Um quadro: decide quem sai, para onde cada mensagem vai e o quanto ela aparece
void Sobreposicao::passo()
{
	const qint64 t = agora();
	const qreal dt = std::clamp(double(t - ultimo_), 0.0, 100.0);
	ultimo_ = t;
	const qreal espaco = qMax(config_.nome.tamanho, config_.texto.tamanho) * 0.35;
	bool mexendo = false;

	itens_.removeIf([t](const Item &i) { return i.saida && t - i.saida >= i.duracao; });
	qreal total = 0;
	int ficam = 0;
	for (Item &i : itens_) {
		if (i.imagem.isNull())
			i.imagem = desenharMensagem(i.m, config_, width(), devicePixelRatioF(), i.altura);
		if (!i.saida && !movendo_ && config_.sumir > 0 && t - i.chegou >= config_.sumir * 1000ll) {
			i.saida = t;
			i.duracao = DESVANECER;
		}
		if (!i.empurrada) {
			total += i.altura + espaco;
			ficam++;
		}
	}
	// Nao cabe: a mais antiga sai por baixo, rapido, para dar lugar
	for (Item &i : itens_) {
		if (total - espaco <= height() - 2 * MARGEM || ficam <= 1)
			break;
		if (i.empurrada)
			continue;
		i.empurrada = true;
		i.saida = t;
		i.duracao = EMPURRAR;
		total -= i.altura + espaco;
		ficam--;
	}

	// A mais nova fica no alto e empurra as outras para baixo
	qreal alvo = MARGEM;
	const qreal anda = 1 - std::exp(-dt / 85.0);
	for (int k = int(itens_.size()) - 1; k >= 0; k--) {
		Item &i = itens_[k];
		if (!i.posta) {
			i.posta = true;
			i.y = alvo - 10; // entra descendo de leve
		}
		i.y += (alvo - i.y) * anda;
		if (std::abs(alvo - i.y) < 0.3)
			i.y = alvo;
		const qreal entrada = qMin(1.0, double(t - i.chegou) / ENTRAR);
		i.opaca = entrada * (2 - entrada);
		if (i.saida) {
			const qreal s = qMin(1.0, double(t - i.saida) / i.duracao);
			i.opaca *= 1 - s * s * (3 - 2 * s); // comeca e termina devagar
		}
		mexendo = mexendo || i.y != alvo || entrada < 1 || i.saida;
		alvo += i.altura + espaco;
	}
	if (!mexendo)
		quadros_.stop();
	update();
}

void Sobreposicao::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	const int opaco = config_.fundo * 255 / 100;
	if (movendo_) {
		p.fillRect(rect(), QColor(12, 12, 12, qMax(opaco, 150)));
		p.setPen(QPen(QColor(230, 230, 230), 2));
		p.drawRect(rect().adjusted(1, 1, -1, -1));
		p.fillRect(QRect(width() - CANTO, height() - CANTO, CANTO, CANTO), QColor(230, 230, 230));
		if (itens_.isEmpty()) {
			p.setFont(montarFonte(config_.texto));
			p.setPen(Qt::white);
			p.drawText(rect().adjusted(MARGEM, MARGEM, -MARGEM, -MARGEM), Qt::AlignCenter | Qt::TextWordWrap,
				   QString::fromUtf8(obs_module_text("Sobre.Mover.Dica")));
		}
	} else if (opaco > 0) {
		// O fundo acompanha a mensagem mais visivel, sem aparecer nem sumir de repente
		qreal maior = 0;
		for (const Item &i : itens_)
			maior = qMax(maior, i.opaca);
		p.fillRect(rect(), QColor(12, 12, 12, int(opaco * maior)));
	}
	for (const Item &i : itens_) {
		p.setOpacity(i.opaca);
		p.drawPixmap(QPointF(0, i.y - FOLGA), i.imagem);
	}
}
void Sobreposicao::mousePressEvent(QMouseEvent *e)
{
	if (!movendo_ || e->button() != Qt::LeftButton)
		return;
	arrastando_ = true;
	esticando_ = e->position().x() > width() - CANTO && e->position().y() > height() - CANTO;
	origem_ = e->globalPosition().toPoint();
	inicial_ = geometry();
}

void Sobreposicao::mouseMoveEvent(QMouseEvent *e)
{
	if (!movendo_ || !arrastando_)
		return;
	const QPoint d = e->globalPosition().toPoint() - origem_;
	if (esticando_)
		resize(qMax(200, inicial_.width() + d.x()), qMax(120, inicial_.height() + d.y()));
	else
		move(inicial_.topLeft() + d);
}

void Sobreposicao::mouseReleaseEvent(QMouseEvent *)
{
	arrastando_ = false;
}
