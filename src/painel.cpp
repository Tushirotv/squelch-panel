#include "painel.hpp"
#include "config.hpp"
#include "icones.hpp"
#include <obs-module.h>
#include <util/config-file.h>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

static QString T(const char *chave)
{
	return QString::fromUtf8(obs_module_text(chave));
}

static QString nomeFaixa(int n)
{
	config_t *perfil = obs_frontend_get_profile_config();
	const QByteArray chave = "Track" + QByteArray::number(n) + "Name";
	const char *nome = perfil ? config_get_string(perfil, "AdvOut", chave.constData()) : nullptr;
	return nome && *nome ? QString::fromUtf8(nome) : T("Faixa").arg(n);
}

static QString nomePrincipal()
{
	obs_service_t *s = obs_frontend_get_streaming_service(); // sem posse
	if (!s)
		return T("Principal");
	obs_data_t *a = obs_service_get_settings(s);
	const QString nome = QString::fromUtf8(obs_data_get_string(a, "service"));
	obs_data_release(a);
	return nome.isEmpty() ? T("Principal") : T("PrincipalNome").arg(nome);
}

Painel::Painel(QWidget *pai) : QWidget(pai)
{
	auto *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(0, 0, 0, 0);
	coluna->setSpacing(0);

	lista_ = new QTreeWidget(this);
	lista_->setColumnCount(3);
	lista_->setHeaderLabels({T("Coluna.Destino"), T("Coluna.Estado"), T("Coluna.Som")});
	lista_->setRootIsDecorated(false);
	lista_->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
	lista_->header()->setStretchLastSection(true);
	lista_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	coluna->addWidget(lista_);

	auto *barra = new QToolBar(this);
	barra->setIconSize(QSize(16, 16));
	barra->setFloatable(false);
	barra->setMovable(false);
	auto botao = [&](const char *texto, const char *icone, void (Painel::*acao)()) {
		QAction *a = barra->addAction(T(texto));
		a->setToolTip(T(texto));
		barra->widgetForAction(a)->setProperty("class", icone);
		connect(a, &QAction::triggered, this, acao);
		return a;
	};
	adicionar_ = botao("Adicionar", "btn-tool", &Painel::adicionar);
	remover_ = botao("Remover", "btn-tool", &Painel::remover);
	barra->addSeparator();
	configurar_ = botao("Configurar", "btn-tool", &Painel::configurar);
	barra->addSeparator();
	alternar_ = botao("Iniciar", "btn-tool", &Painel::alternar);
	coluna->addWidget(barra);
	vestirBotoes();

	connect(lista_, &QTreeWidget::itemSelectionChanged, this, &Painel::atualizar);
	connect(lista_, &QTreeWidget::itemDoubleClicked, this, &Painel::configurar);
	connect(lista_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item, int coluna) {
		const int i = lista_->indexOfTopLevelItem(item) - 1;
		if (mexendo_ || coluna != 0 || i < 0 || i >= destinos_.size())
			return;
		destinos_[i]->config.junto = item->checkState(0) == Qt::Checked;
		salvar();
	});
	connect(&relogio_, &QTimer::timeout, this, [this] {
		for (Destino *d : destinos_)
			d->medir();
		atualizar();
	});
	relogio_.start(1000);
	obs_frontend_add_event_callback(aoEvento, this);
	remontar();
}

Painel::~Painel()
{
	encerrar();
}

void Painel::encerrar()
{
	relogio_.stop();
	obs_frontend_remove_event_callback(aoEvento, this);
	for (Destino *d : destinos_)
		d->soltar();
}

void Painel::aoEvento(enum obs_frontend_event e, void *dado)
{
	static_cast<Painel *>(dado)->evento(e);
}

void Painel::evento(enum obs_frontend_event e)
{
	switch (e) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_PROFILE_CHANGED:
		carregar();
		break;
	case OBS_FRONTEND_EVENT_PROFILE_CHANGING:
		for (Destino *d : destinos_)
			d->soltar();
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STARTING:
		pediuParar_ = principalCaiu_ = false;
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STARTED: {
		obs_output_t *principal = obs_frontend_get_streaming_output();
		for (Destino *d : destinos_)
			if (d->config.junto)
				d->iniciar(principal);
		obs_output_release(principal);
		break;
	}
	case OBS_FRONTEND_EVENT_STREAMING_STOPPING:
		pediuParar_ = true;
		for (Destino *d : destinos_)
			d->parar();
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
		// Sem pedido de parada, foi queda da principal: os outros destinos seguem no ar
		principalCaiu_ = !pediuParar_;
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		encerrar();
		return;
	default:
		return;
	}
	atualizar();
}

void Painel::carregar()
{
	qDeleteAll(destinos_);
	destinos_.clear();
	for (const ConfigDestino &c : lerDestinos()) {
		auto *d = new Destino(c, this);
		connect(d, &Destino::mudou, this, &Painel::atualizar);
		destinos_.append(d);
	}
	carregado_ = true;
	blog(LOG_INFO, "[squelch-panel] %d destinos carregados", int(destinos_.size()));
	remontar();
}

void Painel::salvar()
{
	if (!carregado_)
		return;
	QList<ConfigDestino> todos;
	for (Destino *d : destinos_)
		todos.append(d->config);
	if (!salvarDestinos(todos))
		QMessageBox::warning(this, T("Painel.Titulo"), T("Erro.Salvar"));
}

void Painel::remontar()
{
	const int atual = lista_->indexOfTopLevelItem(lista_->currentItem());
	mexendo_ = true;
	lista_->clear();
	new QTreeWidgetItem(lista_);
	for (Destino *d : destinos_) {
		auto *item = new QTreeWidgetItem(lista_);
		item->setCheckState(0, d->config.junto ? Qt::Checked : Qt::Unchecked);
		item->setToolTip(0, T("Junto.Dica"));
	}
	mexendo_ = false;
	if (atual >= 0 && atual < lista_->topLevelItemCount())
		lista_->setCurrentItem(lista_->topLevelItem(atual));
	atualizar();
}

void Painel::atualizar()
{
	if (lista_->topLevelItemCount() != destinos_.size() + 1)
		return;
	mexendo_ = true;
	const bool principalNoAr = obs_frontend_streaming_active();
	QTreeWidgetItem *p = lista_->topLevelItem(0);
	p->setText(0, nomePrincipal());
	p->setText(1, principalNoAr ? T("Estado.NoAr") : principalCaiu_ ? T("Erro.Caiu") : T("Estado.Parado"));
	p->setText(2, T("Principal.Som"));
	p->setToolTip(2, T("Principal.Som.Dica"));

	for (int i = 0; i < destinos_.size(); i++) {
		Destino *d = destinos_[i];
		QString texto, dica;
		switch (d->estado()) {
		case Destino::Estado::Parado:
			texto = d->config.chave.isEmpty() || d->config.servidor.isEmpty() ? T("Estado.SemChave") : T("Estado.Parado");
			break;
		case Destino::Estado::Conectando:
			texto = T("Estado.Conectando");
			break;
		case Destino::Estado::NoAr:
			texto = T("Estado.NoArKbps").arg(d->kbps());
			if (d->perda() >= 0.1)
				texto += T("Estado.Perda").arg(d->perda(), 0, 'f', 1);
			break;
		case Destino::Estado::Reconectando:
			texto = T("Estado.Reconectando");
			break;
		case Destino::Estado::Parando:
			texto = T("Estado.Parando");
			break;
		case Destino::Estado::Erro:
			texto = T(d->erro().toUtf8().constData());
			dica = T((d->erro() + ".Dica").toUtf8().constData());
			break;
		}
		QTreeWidgetItem *item = lista_->topLevelItem(i + 1);
		item->setText(0, d->config.nome);
		item->setText(1, texto);
		item->setToolTip(1, dica.isEmpty() ? texto : dica);
		item->setText(2, nomeFaixa(d->config.faixa));
		item->setToolTip(2, nomeFaixa(d->config.faixa));
	}
	mexendo_ = false;

	Destino *d = escolhido();
	const bool ativo = d && d->ativo();
	remover_->setEnabled(d && !ativo);
	configurar_->setEnabled(d && !ativo);
	alternar_->setEnabled(d && (ativo || principalNoAr));
	const QString texto = ativo ? T("Parar") : principalNoAr ? T("Iniciar") : T("Iniciar.Antes");
	if (alternar_->toolTip() != texto) {
		alternar_->setText(texto);
		alternar_->setToolTip(texto);
		vestirBotoes();
	}
}

void Painel::vestirBotoes()
{
	const Destino *d = escolhido();
	const QColor cor = palette().color(QPalette::ButtonText);
	adicionar_->setIcon(desenharBotao(Icone::Adicionar, cor));
	remover_->setIcon(desenharBotao(Icone::Remover, cor));
	configurar_->setIcon(desenharBotao(Icone::Configurar, cor));
	alternar_->setIcon(desenharBotao(d && d->ativo() ? Icone::Parar : Icone::Transmitir, cor));
}

void Painel::changeEvent(QEvent *e)
{
	QWidget::changeEvent(e);
	if (alternar_ && (e->type() == QEvent::PaletteChange || e->type() == QEvent::StyleChange))
		vestirBotoes();
}

Destino *Painel::escolhido() const
{
	const QList<QTreeWidgetItem *> marcados = lista_->selectedItems();
	const int i = marcados.isEmpty() ? -1 : lista_->indexOfTopLevelItem(marcados.first()) - 1;
	return i >= 0 && i < destinos_.size() ? destinos_[i] : nullptr;
}

bool Painel::editar(ConfigDestino &c, bool novo)
{
	QDialog janela(this);
	janela.setWindowTitle(novo ? T("Adicionar") : T("Configurar"));
	janela.setMinimumWidth(460);
	auto *form = new QFormLayout(&janela);

	auto *nome = new QLineEdit(c.nome, &janela);
	auto *servidor = new QLineEdit(c.servidor, &janela);
	servidor->setPlaceholderText(T("Servidor.Dica"));
	auto *chave = new QLineEdit(c.chave, &janela);
	chave->setEchoMode(QLineEdit::Password);
	auto *mostrar = new QPushButton(T("Mostrar"), &janela);
	mostrar->setCheckable(true);
	connect(mostrar, &QPushButton::toggled, &janela, [=](bool sim) {
		chave->setEchoMode(sim ? QLineEdit::Normal : QLineEdit::Password);
		mostrar->setText(sim ? T("Esconder") : T("Mostrar"));
	});
	auto *linha = new QHBoxLayout();
	linha->addWidget(chave);
	linha->addWidget(mostrar);
	auto *som = new QComboBox(&janela);
	for (int i = 1; i <= 6; i++)
		som->addItem(nomeFaixa(i));
	som->setCurrentIndex(c.faixa - 1);
	auto *junto = new QCheckBox(T("Junto"), &janela);
	junto->setChecked(novo || c.junto || c.chave.isEmpty());

	form->addRow(T("Nome"), nome);
	form->addRow(T("Servidor"), servidor);
	form->addRow(T("Chave"), linha);
	form->addRow(T("Coluna.Som"), som);
	form->addRow(QString(), junto);
	auto *botoes = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &janela);
	form->addRow(botoes);
	connect(botoes, &QDialogButtonBox::rejected, &janela, &QDialog::reject);
	connect(botoes, &QDialogButtonBox::accepted, &janela, [&] {
		const QString s = servidor->text().trimmed();
		if (nome->text().trimmed().isEmpty() || !(s.startsWith("rtmp://") || s.startsWith("rtmps://"))) {
			QMessageBox::warning(&janela, T("Painel.Titulo"), T("Erro.Campos"));
			return;
		}
		janela.accept();
	});
	if (janela.exec() != QDialog::Accepted)
		return false;
	c = {nome->text().trimmed(), servidor->text().trimmed(), chave->text().trimmed(), som->currentIndex() + 1,
	     junto->isChecked()};
	return true;
}

void Painel::adicionar()
{
	ConfigDestino c;
	if (!carregado_ || !editar(c, true))
		return;
	auto *d = new Destino(c, this);
	connect(d, &Destino::mudou, this, &Painel::atualizar);
	destinos_.append(d);
	salvar();
	remontar();
}

void Painel::configurar()
{
	Destino *d = escolhido();
	if (!d || d->ativo())
		return;
	ConfigDestino c = d->config;
	if (!editar(c, false) || !destinos_.contains(d) || d->ativo())
		return;
	d->config = c;
	d->soltar();
	salvar();
	remontar();
}

void Painel::remover()
{
	Destino *d = escolhido();
	if (!d || d->ativo())
		return;
	if (QMessageBox::question(this, T("Remover"), T("Remover.Pergunta").arg(d->config.nome)) != QMessageBox::Yes)
		return;
	if (!destinos_.removeOne(d))
		return;
	delete d;
	salvar();
	remontar();
}

void Painel::alternar()
{
	Destino *d = escolhido();
	if (!d)
		return;
	if (d->ativo()) {
		d->parar();
		return;
	}
	obs_output_t *principal = obs_frontend_get_streaming_output();
	d->iniciar(principal);
	obs_output_release(principal);
}
