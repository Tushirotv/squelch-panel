#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QPixmap>
#include <QTimer>
#include <QWidget>
#include <memory>
#include <obs-frontend-api.h>
#include "infolive.hpp"

class QAction;
class QComboBox;
class QCompleter;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;

// O que se sabe de um jogo numa plataforma
struct Ficha {
	QPixmap capa;
	qint64 publico = -1;
	bool parcial = false, capaPedida = false, publicoPedido = false;
	QElapsedTimer idade; // do publico
};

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
	void limparJogo();
	void conferirJogo(); // o jogo escrito existe na Twitch e na Kick?
	void mostrarJogo();
	void mostrarFicha();
	void buscarFicha(int plataforma, const Categoria &k);
	void fichaMudou();
	const Ficha *ficha(int plataforma, const QString &nome) const;
	void escolherNaKick(int linha);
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
	QFormLayout *form_;
	QWidget *quadroJogo_;
	QLabel *jogo_, *capaJogo_;
	QComboBox *naKick_, *categoriaYouTube_;
	QTimer digitando_, salvando_, conferindo_, publico_;
	QHash<QString, Ficha> fichas_[2]; // Twitch e Kick
	Categoria jogoCategoria_[2];
	enum class Jogo { Nada, Procurando, Achou, NaoAchou, SemResposta };
	Jogo jogoEstado_[2] = {Jogo::Nada, Jogo::Nada}; // Twitch e Kick
	QString jogoAchado_[2], jogoConferido_;
	QStringList parecidosKick_;
	int vezJogo_ = 0;
	ConfigInfo config_;
	QString resultado_[3], dica_[3]; // texto do ultimo envio
	bool enviando_[3] = {}, falhou_[3] = {};
	std::shared_ptr<QString> capaEnviada_ = std::make_shared<QString>();
	bool carregado_ = false, mexendo_ = false, leuTwitch_ = false;
};
