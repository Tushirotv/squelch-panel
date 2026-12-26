#pragma once
#include <QList>
#include <QPair>
#include <QRect>
#include "destino.hpp"

// Destinos guardados na pasta do perfil atual do OBS
QList<ConfigDestino> lerDestinos();
bool salvarDestinos(const QList<ConfigDestino> &lista);

struct EstiloTexto {
	QString fonte = "Barlow";
	int tamanho = 20; // pixels
	int peso = 500;   // 100 a 900
};

// Chat transparente por cima do jogo
struct ConfigSobre {
	bool ligado = false;
	QRect area = QRect(40, 300, 420, 420);
	EstiloTexto nome{"Barlow", 20, 700}, texto;
	int contorno = 1; // pixels, 0 = sem contorno
	int fundo = 0;   // opacidade do fundo, 0 a 100
	int sumir = 30;  // segundos ate comecar a se desvanecer; 0 = nunca
};

struct ConfigChat {
	QString twitch, kick; // nome do canal; vazio desliga
	int letraPainel = 0;  // tamanho no painel do OBS; 0 = o do tema
	ConfigSobre sobre;
};

// App criado na plataforma e autorizacao da conta. Segredo e renovacao ficam cifrados pelo Windows.
struct ConfigConta {
	QString app, segredo, renovar, nome, id;
};
QList<ConfigConta> lerContas(); // sempre 3, na ordem de Plataforma
bool salvarContas(const QList<ConfigConta> &lista);

// Painel de informacoes da live
struct ConfigInfo {
	QString titulo, categoria, descricao, privacidade, capa; // privacidade vazia = nao mudar
	QString categoriaYouTube;                                // numero da categoria de la; vazia = pelo jogo
	bool marcadas[3] = {true, true, true};
	QList<QPair<QString, QString>> jogosKick; // jogo na Twitch, nome dele na Kick: so os que tem nome diferente

	QString naKick(const QString &jogo) const; // o proprio nome, se nao houver outro escolhido
	void lembrarNaKick(const QString &jogo, const QString &nome); // nome vazio: esquece
};
ConfigInfo lerInfo();
bool salvarInfo(const ConfigInfo &c);

ConfigChat lerChat();
bool salvarChat(const ConfigChat &c);
