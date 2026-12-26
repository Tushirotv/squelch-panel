#pragma once
#include <QByteArray>
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QPair>
#include <QTimer>
#include <QUrl>
#include <functional>
#include <obs-frontend-api.h>
#include "chat.hpp"
#include "config.hpp"

// Enderecos oficiais das plataformas; o programa de testes troca por um servidor local
struct Enderecos {
	QString twitchId = "https://id.twitch.tv/oauth2", twitchApi = "https://api.twitch.tv/helix";
	QString kickId = "https://id.kick.com/oauth", kickApi = "https://api.kick.com/public";
	QString googleEntrar = "https://accounts.google.com/o/oauth2/v2/auth", googleId = "https://oauth2.googleapis.com";
	QString youtubeApi = "https://youtube.googleapis.com/youtube/v3", youtubeEnvio = "https://youtube.googleapis.com/upload/youtube/v3";
	QString twitchAppAntigo; // o primeiro, cadastrado como Confidencial: nao renova a autorizacao
	QString twitchApp; // Client ID do Squelch Panel na Twitch: publico, sem segredo. Usado por quem nao cadastrou um app proprio
};
Enderecos &enderecos();

// campo=valor&campo=valor, tudo codificado
QByteArray formulario(const QList<QPair<QByteArray, QString>> &campos);

static constexpr int PORTA_RETORNO = 48150;
static constexpr const char *RETORNO_KICK = "http://localhost:48150/kick"; // identico ao cadastrado no app da Kick

using Resposta = std::function<void(int codigo, const QByteArray &corpo)>; // codigo 0: sem conexao

class Retorno;

// Conta autorizada numa plataforma. A senha nunca passa por aqui: a pessoa entra no site, no navegador.
class Conta : public QObject {
	Q_OBJECT

public:
	enum class Estado { SemApp, Desligada, Autorizando, Ligada, Vencida };

	Conta(Plataforma p, QObject *pai);
	~Conta() override;
	const Plataforma plataforma;

	Estado estado() const { return estado_; }
	const ConfigConta &config() const { return config_; }
	QString codigo() const { return codigo_; } // da Twitch, para conferir no navegador
	QString erro() const { return erro_; }     // chave de texto da ultima autorizacao que falhou
	bool precisaSegredo() const { return plataforma != Plataforma::Twitch; }

	void carregar(const ConfigConta &c);
	void definirApp(const QString &app, const QString &segredo);
	void autorizar();
	void cancelar();
	void desligar();
	void encerrar(); // ao fechar o OBS: nenhuma resposta chega depois

	void chamar(const QByteArray &metodo, const QString &url, Resposta fim, const QByteArray &corpo = QByteArray(),
		    const QByteArray &tipo = "application/json");
	void comToken(std::function<void(const QByteArray &)> f); // vazio: sem autorizacao ou sem conexao
	void recusado(const QByteArray &token);                   // a plataforma respondeu 401 a este

signals:
	void mudou();
	void guardar();
	void abrir(const QUrl &pagina);

private:
	void mudar(Estado e, const QString &erro = QString());
	void pedir(const QByteArray &metodo, const QString &url, const QByteArray &cabecalhos, const QByteArray &corpo, Resposta fim);
	QByteArray cabecalhos(const QByteArray &token) const;
	QString enderecoToken() const;
	bool receberToken(const QByteArray &corpo);
	void renovar();
	void soltarFila(const QByteArray &token);
	void autorizarTwitch();
	void perguntarTwitch(const QString &aparelho, int intervalo);
	void autorizarNavegador();
	void trocarCodigo(const QString &codigo, const QString &volta, const QString &verificador);
	void identificar();

	Estado estado_ = Estado::SemApp;
	ConfigConta config_;
	QString codigo_, erro_;
	QByteArray acesso_;
	QElapsedTimer idade_;
	qint64 validade_ = 0; // ms
	bool renovando_ = false, encerrada_ = false;
	int vez_ = 0; // muda a cada autorizacao nova ou cancelada
	QList<std::function<void(const QByteArray &)>> fila_;
	Retorno *retorno_ = nullptr;
	QTimer prazo_;
};

class Contas : public QObject {
	Q_OBJECT

public:
	explicit Contas(QObject *pai = nullptr);
	~Contas() override;
	void encerrar();
	QList<Conta *> todas() { return {&twitch, &kick, &youtube}; }

	Conta twitch, kick, youtube;

signals:
	void mudou();

private:
	static void aoEvento(enum obs_frontend_event e, void *dado);
	void carregar();
	void salvar();
	bool carregada_ = false, ouvindo_ = true;
};
