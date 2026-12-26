#pragma once
#include <QTimer>
#include <QWidget>
#include <memory>
#include <obs-frontend-api.h>
#include "infolive.hpp"

class QAction;
class QComboBox;
class QCompleter;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;

// Titulo, categoria e o que e so do YouTube, enviados de uma vez para as contas marcadas
class PainelInfo : public QWidget {
	Q_OBJECT

public:
	explicit PainelInfo(Contas *contas, QWidget *pai = nullptr);
	~PainelInfo() override;

protected:
	void changeEvent(QEvent *e) override;

#ifdef TESTES
public:
#else
private:
#endif
	static void aoEvento(enum obs_frontend_event e, void *dado);
	void carregar();
	void guardar();
	void encerrar();
	void atualizar();
	void aplicar();
	void sugerir();
	void escolherCapa();
	void mostrarCapa();
	void abrirContas();
	void vestirBotoes();

	Contas *contas_;
	QLineEdit *titulo_, *categoria_;
	QPlainTextEdit *descricao_;
	QComboBox *privacidade_;
	QPushButton *capa_, *aplicar_;
	QTreeWidget *lista_;
	QCompleter *sugestoes_;
	QAction *ajustar_ = nullptr;
	QTimer digitando_, salvando_;
	ConfigInfo config_;
	QString resultado_[3], dica_[3]; // texto do ultimo envio
	bool enviando_[3] = {}, falhou_[3] = {};
	std::shared_ptr<QString> capaEnviada_ = std::make_shared<QString>();
	bool carregado_ = false, mexendo_ = false, leuTwitch_ = false;
};
