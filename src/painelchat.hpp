#pragma once
#include <QPointer>
#include <QWidget>
#include <obs-frontend-api.h>
#include "chat.hpp"
#include "config.hpp"

class QAction;
class QLabel;
class QPropertyAnimation;
class QPushButton;
class QTextEdit;
class Sobreposicao;
class Contas;

// Painel do chat junto. Dono das conexoes e da versao transparente.
class PainelChat : public QWidget {
	Q_OBJECT

public:
	explicit PainelChat(Contas *contas, QWidget *pai = nullptr);
	~PainelChat() override;

protected:
	void changeEvent(QEvent *e) override;

#ifdef TESTES // o programa de testes olha o painel por dentro
public:
#else
private:
#endif
	static void aoEvento(enum obs_frontend_event evento, void *dado);
	void carregar();
	void encerrar();
	void aplicarSobre();
	void cuidarYouTube();
	void aplicarLetra();
	void atualizarEstado();
	void chegou(const Mensagem &m);
	template<typename F> void riscar(F qual);
	void configurar();
	void guardarIcones();
	void vestirBotoes();
	void limparTudo();
	bool noTopo() const;
	void irParaTopo();

	QTextEdit *texto_;
	QPushButton *descer_;
	QLabel *estado_;
	QAction *ajustar_ = nullptr, *limpar_ = nullptr, *sobrepor_ = nullptr, *mover_ = nullptr;
	QPropertyAnimation *rolagem_ = nullptr;
	bool seguir_ = true; // acompanha as mensagens novas ate a pessoa rolar para ler as antigas
	QPointer<Sobreposicao> sobre_;
	ChatTwitch twitch_;
	ChatKick kick_;
	Contas *contas_;
	ChatYouTube youtube_;
	ConfigChat config_;
	int novas_ = 0;
	bool carregado_ = false;
};
