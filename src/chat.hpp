#pragma once
#include <QColor>
#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QTimer>
#include <functional>
#include "conexao.hpp"

enum class Plataforma { Twitch, Kick, YouTube };

struct Mensagem {
	Plataforma plataforma = Plataforma::Twitch;
	QString id, usuario, autor, texto; // usuario: nome interno, em minusculas; autor: como aparece
	QColor cor;
	bool dono = false, mod = false;
	bool evento = false; // inscricao, raid etc., sem autor
};

// Leitura de um chat. Reconecta sozinho, com espera crescente.
class Chat : public QObject {
	Q_OBJECT

public:
	enum class Estado { Desligado, Conectando, Ligado, Reconectando, CanalInvalido, SemCota };

	Chat(Plataforma plataforma, QObject *pai);
	void ligar(const QString &canal); // vazio desliga
	virtual void desligar();
	Estado estado() const { return estado_; }
	const Plataforma plataforma;

signals:
	void mudou();
	void mensagem(const Mensagem &m);
	void apagada(Plataforma p, const QString &id);
	void autorApagado(Plataforma p, const QString &usuario);
	void limpo(Plataforma p);

protected:
	virtual QString normalizar(const QString &canal) const = 0; // vazio se invalido
	virtual void conectar() = 0;
	virtual void aoAbrir() {}
	virtual void aoTexto(const QByteArray &dados) = 0;
	virtual void aoResponder(int, const QByteArray &) {}
	virtual QByteArray sinalDeVida() const = 0;

	void ligado();
	void canalInvalido();
	void tentarDeNovo(const QString &motivo);
	void parar(Estado motivo);
	void voltarEm(int ms); // chama conectar() depois, sem contar como falha

	Conexao conexao_;
	QString canal_;

private:
	void mudar(Estado e);
	void vigiar();

	QTimer espera_, vigia_;
	int falhas_ = 0, silencio_ = 0;
	Estado estado_ = Estado::Desligado;
};

class ChatTwitch : public Chat {
public:
	explicit ChatTwitch(QObject *pai) : Chat(Plataforma::Twitch, pai) {}

protected:
	QString normalizar(const QString &canal) const override;
	void conectar() override;
	void aoAbrir() override;
	void aoTexto(const QByteArray &dados) override;
	QByteArray sinalDeVida() const override { return "PING :squelch-panel\r\n"; }

private:
	void linha(const QString &l);
	int tentativa_ = 0;
};

class ChatKick : public Chat {
public:
	explicit ChatKick(QObject *pai) : Chat(Plataforma::Kick, pai) {}

protected:
	QString normalizar(const QString &canal) const override;
	void conectar() override;
	void aoAbrir() override;
	void aoTexto(const QByteArray &dados) override;
	void aoResponder(int codigo, const QByteArray &corpo) override;
	QByteArray sinalDeVida() const override { return R"({"event":"pusher:ping","data":{}})"; }

private:
	enum class Passo { Sala, Chave, Chat } passo_ = Passo::Sala;
	QString sala_, salaDe_;
};

class Conta;

// YouTube: API oficial, com a conta autorizada. So le quando ha live no ar.
// Cada leitura custa 5 de 10.000 pontos diarios e fica aberta ~10 s: uma a cada 15 s da mais de 8 h de live.
class ChatYouTube : public Chat {
public:
	ChatYouTube(Conta *conta, QObject *pai);
	void desligar() override;
	std::function<bool()> transmitindo; // sem transmissao e sem live, para de procurar

protected:
	QString normalizar(const QString &canal) const override { return canal; }
	void conectar() override;
	void aoTexto(const QByteArray &) override {}
	void aoResponder(int codigo, const QByteArray &corpo) override;
	QByteArray sinalDeVida() const override { return QByteArray(); }
	void aoPedaco(const QByteArray &parte);

private:
	void procurar();
	void lote(const QJsonObject &o);

	Conta *conta_;
	int vez_ = 0;
	QString sala_, pagina_;
	QByteArray token_, resto_;
	qsizetype lido_ = 0, inicio_ = -1;
	int nivel_ = 0;
	bool emTexto_ = false, escapado_ = false, acabou_ = false;
	QDateTime desde_; // o historico de antes de ligar nao e mostrado
	QElapsedTimer ciclo_, ultima_;
};