#pragma once
#include <QList>
#include <QTimer>
#include <QWidget>
#include <obs-frontend-api.h>
#include "destino.hpp"

class QAction;
class QTreeWidget;
class QTreeWidgetItem;

// Painel do multistream. So usa componentes padrao do Qt e os icones do tema do OBS.
class Painel : public QWidget {
	Q_OBJECT

public:
	explicit Painel(QWidget *pai = nullptr);
	~Painel() override;

protected:
	void changeEvent(QEvent *e) override;

private:
	static void aoEvento(enum obs_frontend_event evento, void *dado);
	void evento(enum obs_frontend_event evento);
	void carregar();
	void salvar();
	void encerrar();
	void remontar();
	void atualizar();
	Destino *escolhido() const;
	bool editar(ConfigDestino &c, bool novo);
	void adicionar();
	void remover();
	void configurar();
	void alternar();
	void vestirBotoes();

	QTreeWidget *lista_;
	QAction *adicionar_ = nullptr, *remover_ = nullptr, *configurar_ = nullptr, *alternar_ = nullptr;
	QList<Destino *> destinos_;
	QTimer relogio_;
	bool carregado_ = false;
	bool mexendo_ = false;
	bool pediuParar_ = false;
	bool principalCaiu_ = false;
};
