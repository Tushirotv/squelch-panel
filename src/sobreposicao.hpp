#pragma once
#include <QDateTime>
#include <QList>
#include <QTimer>
#include <QWidget>
#include "chat.hpp"
#include "config.hpp"

// Icone e cor da plataforma, iguais no painel e na versao transparente
void desenharIcone(QPainter &p, Plataforma plataforma, const QRectF &area, bool contorno);
QColor corPlataforma(Plataforma p);
QColor corLegivel(QColor cor, const QColor &fundo);

// Uma mensagem pronta: icone, nome e texto no estilo escolhido. "altura" recebe so a do texto.
QPixmap desenharMensagem(const Mensagem &m, const ConfigSobre &c, int largura, qreal dpr, qreal &altura);

// Chat transparente por cima do jogo: o mouse atravessa e as capturas de tela nao o enxergam.
class Sobreposicao : public QWidget {
	Q_OBJECT

public:
	explicit Sobreposicao(QWidget *pai);
	void configurar(const ConfigSobre &c);
	void mover(bool sim); // sim: aparece a moldura e o mouse passa a valer
	void adicionar(const Mensagem &m);
	void apagar(Plataforma p, const QString &id);
	void apagarAutor(Plataforma p, const QString &usuario);
	void limpar();
	void limpar(Plataforma p);

signals:
	void posicionada(QRect area);

protected:
	void paintEvent(QPaintEvent *) override;
	void resizeEvent(QResizeEvent *) override;
	void showEvent(QShowEvent *) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;

private:
	struct Item {
		Mensagem m;
		qint64 chegou = 0;
		qint64 saida = 0; // quando comecou a se desvanecer; 0 = ainda nao
		int duracao = 0;
		bool empurrada = false, posta = false;
		qreal y = 0, altura = 0, opaca = 0;
		QPixmap imagem; // texto pronto; animar so move e muda a opacidade
	};
	void refazer();
	void acordar();
	void passo();

	QList<Item> itens_;
	ConfigSobre config_;
	QTimer relogio_; // uma vez por segundo, so para notar quem passou do tempo
	QTimer quadros_; // 60 por segundo, ligado apenas enquanto algo se move
	qint64 ultimo_ = 0;
	bool movendo_ = false, esticando_ = false, arrastando_ = false;
	QPoint origem_;
	QRect inicial_;
};
