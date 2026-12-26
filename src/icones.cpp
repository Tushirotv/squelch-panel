#include "icones.hpp"
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>

static void balao(QPainterPath &c, QRectF r, qreal bico)
{
	c.moveTo(r.left(), r.top());
	c.lineTo(r.right(), r.top());
	c.lineTo(r.right(), r.bottom());
	c.lineTo(r.left() + 2 * bico, r.bottom());
	c.lineTo(r.left() + bico * 0.6, r.bottom() + bico);
	c.lineTo(r.left() + bico * 0.6, r.bottom());
	c.lineTo(r.left(), r.bottom());
	c.closeSubpath();
}

static void desenhar(QPainter &p, Icone qual, const QColor &cor) // grade de 16 x 16
{
	p.setPen(QPen(cor, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	p.setBrush(Qt::NoBrush);
	QPainterPath c;
	switch (qual) {
	case Icone::Adicionar:
		p.drawLine(QPointF(8, 2.5), QPointF(8, 13.5));
		p.drawLine(QPointF(2.5, 8), QPointF(13.5, 8));
		break;
	case Icone::Remover: // lixeira
		p.drawLine(QPointF(2.2, 4), QPointF(13.8, 4));
		p.drawPolyline(QPolygonF({{6, 3.8}, {6, 1.9}, {10, 1.9}, {10, 3.8}}));
		p.drawPolyline(QPolygonF({{3.6, 4.2}, {4.3, 14}, {11.7, 14}, {12.4, 4.2}}));
		p.drawLine(QPointF(6.6, 7), QPointF(6.6, 11.4));
		p.drawLine(QPointF(9.4, 7), QPointF(9.4, 11.4));
		break;
	case Icone::Configurar: // engrenagem de 8 dentes
		for (int i = 0; i < 8; i++) {
			p.save();
			p.translate(8, 8);
			p.rotate(i * 45);
			p.fillRect(QRectF(-1.3, -7.2, 2.6, 3), cor);
			p.restore();
		}
		p.setPen(QPen(cor, 2.4));
		p.drawEllipse(QPointF(8, 8), 3.8, 3.8);
		break;
	case Icone::Transmitir: // antena: ponto com ondas dos dois lados
		for (const qreal r : {3.6, 6.6}) {
			const QRectF a(8 - r, 8 - r, 2 * r, 2 * r);
			p.drawArc(a, -48 * 16, 96 * 16);
			p.drawArc(a, 132 * 16, 96 * 16);
		}
		p.setPen(Qt::NoPen);
		p.setBrush(cor);
		p.drawEllipse(QPointF(8, 8), 1.7, 1.7);
		break;
	case Icone::Parar:
		p.setPen(Qt::NoPen);
		p.setBrush(cor);
		p.drawRoundedRect(QRectF(3.5, 3.5, 9, 9), 1, 1);
		break;
	case Icone::LimparChat: // balao com X
		balao(c, QRectF(1.5, 2, 13, 9.5), 2.6);
		p.drawPath(c);
		p.drawLine(QPointF(6, 4.8), QPointF(10, 8.8));
		p.drawLine(QPointF(10, 4.8), QPointF(6, 8.8));
		break;
	case Icone::SobreJogo: // balao cheio dentro de um monitor
		p.drawRoundedRect(QRectF(1, 2, 14, 9.8), 1, 1);
		p.drawLine(QPointF(5, 14.4), QPointF(11, 14.4));
		p.setPen(Qt::NoPen);
		p.setBrush(cor);
		balao(c, QRectF(3.4, 4.3, 6, 3.4), 1.5);
		p.drawPath(c);
		break;
	case Icone::Mouse: // seta do cursor
		c.addPolygon(QPolygonF({{3.5, 1.8}, {3.5, 12.6}, {6.4, 10}, {8.3, 14.2}, {10.3, 13.3}, {8.4, 9.2}, {12.3, 8.9}}));
		c.closeSubpath();
		p.drawPath(c);
		break;
	}
}

QIcon desenharBotao(Icone qual, const QColor &cor)
{
	QIcon icone;
	for (const int escala : {1, 2, 3}) {
		QPixmap imagem(16 * escala, 16 * escala);
		imagem.fill(Qt::transparent);
		QPainter p(&imagem);
		p.setRenderHint(QPainter::Antialiasing);
		p.scale(escala, escala);
		desenhar(p, qual, cor);
		p.end();
		QPixmap fraca(imagem.size());
		fraca.fill(Qt::transparent);
		p.begin(&fraca);
		p.setOpacity(0.4);
		p.drawPixmap(0, 0, imagem);
		p.end();
		imagem.setDevicePixelRatio(escala);
		fraca.setDevicePixelRatio(escala);
		icone.addPixmap(imagem, QIcon::Normal);
		icone.addPixmap(fraca, QIcon::Disabled);
	}
	return icone;
}
