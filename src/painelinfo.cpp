#include "painelinfo.hpp"
#include "icones.hpp"
#include <obs-module.h>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QCompleter>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImageReader>
#include <QLabel>
#include <QListView>
#include <QLocale>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QStringListModel>
#include <QTabWidget>
#include <QTime>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <cmath>

static QString T(const QString &chave)
{
	return QString::fromUtf8(obs_module_text(chave.toUtf8().constData()));
}

static const char *const NOMES[3] = {"Twitch", "Kick", "YouTube"};

static QLabel *negrito(const char *chave, QWidget *pai)
{
	auto *r = new QLabel(T(chave), pai);
	QFont f = r->font();
	f.setBold(true);
	r->setFont(f);
	return r;
}

// Categorias de video do YouTube, pelo numero de la
static const char *const CATEGORIAS_YOUTUBE[] = {"20", "22", "24", "28", "27", "26", "10", "23", "17", "1", "25"};

static QString chaveJogo(const QString &nome)
{
	return nome.simplified().toLower();
}

// 940, 1,2 mil, 38 mil, 1,1 mi
static QString textoPublico(const Ficha *f)
{
	if (!f || f->publico < 0)
		return QString();
	const QLocale lingua(QString::fromUtf8(obs_initialized() ? obs_get_locale() : "pt-BR").replace('-', '_'));
	QString n = lingua.toString(f->publico);
	if (f->publico >= 1000) {
		const bool milhao = f->publico >= 1000000;
		const double v = double(f->publico) / (milhao ? 1000000 : 1000);
		const double curto = v < 10 ? std::floor(v * 10) / 10 : std::floor(v);
		n = T(milhao ? "Info.Publico.Milhao" : "Info.Publico.Mil").arg(lingua.toString(curto, 'f', v < 10 && curto != std::floor(curto) ? 1 : 0));
	}
	return T(f->parcial ? "Info.Publico.Parcial" : "Info.Publico").arg(n);
}

// Linha da lista de jogos: capa, nome e quem assiste agora
class LinhaJogo : public QStyledItemDelegate {
public:
	LinhaJogo(std::function<const Ficha *(const QString &)> ficha, QObject *pai) : QStyledItemDelegate(pai), ficha_(std::move(ficha)) {}

	QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return QSize(180, 46); }

	void paint(QPainter *p, const QStyleOptionViewItem &opcao, const QModelIndex &indice) const override
	{
		QStyleOptionViewItem o = opcao;
		initStyleOption(&o, indice);
		const QString nome = o.text;
		o.text.clear();
		(o.widget ? o.widget->style() : QApplication::style())->drawControl(QStyle::CE_ItemViewItem, &o, p, o.widget);
		const Ficha *f = ficha_(nome);
		QColor cor = o.palette.color(o.state & QStyle::State_Selected ? QPalette::HighlightedText : QPalette::Text);
		p->save();
		p->setRenderHint(QPainter::SmoothPixmapTransform);
		const QRect capa(o.rect.left() + 6, o.rect.top() + 4, 27, 38);
		QColor fraca = cor;
		fraca.setAlpha(30);
		if (f && !f->capa.isNull())
			p->drawPixmap(capa, f->capa);
		else
			p->fillRect(capa, fraca);
		const QRect texto = o.rect.adjusted(42, 5, -6, -5);
		const QString publico = textoPublico(f);
		p->setPen(cor);
		p->setFont(o.font);
		p->drawText(texto, Qt::AlignLeft | (publico.isEmpty() ? Qt::AlignVCenter : Qt::AlignTop), o.fontMetrics.elidedText(nome, Qt::ElideRight, texto.width()));
		cor.setAlpha(165);
		p->setPen(cor);
		p->drawText(texto, Qt::AlignLeft | Qt::AlignBottom, o.fontMetrics.elidedText(publico, Qt::ElideRight, texto.width()));
		p->restore();
	}

private:
	std::function<const Ficha *(const QString &)> ficha_;
};

PainelInfo::PainelInfo(Contas *contas, QWidget *pai) : QWidget(pai), contas_(contas)
{
	auto *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(0, 0, 0, 0);
	coluna->setSpacing(0);

	auto *rolagem = new QScrollArea(this);
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	auto *folha = new QWidget(rolagem);
	auto *form = new QFormLayout(folha);
	form->setRowWrapPolicy(QFormLayout::WrapLongRows);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	titulo_ = new QLineEdit(folha);
	titulo_->setMaxLength(100); // o menor limite entre as plataformas, do YouTube
	categoria_ = new QLineEdit(folha);
	categoria_->setMaxLength(100);
	categoria_->setPlaceholderText(T("Info.Categoria.Dica"));
	sugestoes_ = new QCompleter(new QStringListModel(this), this);
	sugestoes_->setCaseSensitivity(Qt::CaseInsensitive);
	sugestoes_->setFilterMode(Qt::MatchContains);
	sugestoes_->setMaxVisibleItems(6);
	sugestoes_->popup()->setMinimumWidth(280); // o painel costuma ser estreito para o nome inteiro
	categoria_->setCompleter(sugestoes_);
	sugestoes_->popup()->setItemDelegate(new LinhaJogo([this](const QString &nome) {
		return ficha(contas_->twitch.estado() == Conta::Estado::Ligada ? 0 : 1, nome); // de onde vem a lista
	}, sugestoes_->popup()));
	form->addRow(T("Info.TituloLive"), titulo_);
	form->addRow(T("Info.Categoria"), categoria_);
	quadroJogo_ = new QWidget(folha);
	auto *ladoALado = new QHBoxLayout(quadroJogo_);
	ladoALado->setContentsMargins(0, 0, 0, 0);
	capaJogo_ = new QLabel(quadroJogo_);
	capaJogo_->setFixedSize(39, 54);
	capaJogo_->setScaledContents(true);
	jogo_ = new QLabel(quadroJogo_);
	jogo_->setWordWrap(true);
	ladoALado->addWidget(capaJogo_, 0, Qt::AlignTop);
	ladoALado->addWidget(jogo_, 1);
	form->addRow(QString(), quadroJogo_);
	naKick_ = new QComboBox(folha);
	naKick_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	naKick_->setMinimumContentsLength(12);
	naKick_->setToolTip(T("Info.Jogo.NaKick.Dica"));
	form->addRow(T("Info.Jogo.NaKick"), naKick_);
	form_ = form;
	form->addRow(negrito("Info.SoYouTube", folha));
	categoriaYouTube_ = new QComboBox(folha);
	categoriaYouTube_->addItem(T("Info.CatYouTube.Auto"), QString());
	for (const char *n : CATEGORIAS_YOUTUBE)
		categoriaYouTube_->addItem(T(QString("Info.CatYouTube.") + n), QString(n));
	categoriaYouTube_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	categoriaYouTube_->setMinimumContentsLength(12);
	categoriaYouTube_->setToolTip(T("Info.CatYouTube.Dica"));
	form->addRow(T("Info.Categoria"), categoriaYouTube_);
	descricao_ = new QPlainTextEdit(folha);
	descricao_->setPlaceholderText(T("Info.Descricao.Dica"));
	descricao_->setTabChangesFocus(true);
	descricao_->setFixedHeight(72);
	form->addRow(T("Info.Descricao"), descricao_);
	privacidade_ = new QComboBox(folha);
	privacidade_->addItem(T("Info.Privacidade.Manter"), QString());
	privacidade_->addItem(T("Info.Privacidade.Publica"), "public");
	privacidade_->addItem(T("Info.Privacidade.NaoListada"), "unlisted");
	privacidade_->addItem(T("Info.Privacidade.Privada"), "private");
	form->addRow(T("Info.Privacidade"), privacidade_);
	capa_ = new QPushButton(folha);
	auto *semCapa = new QPushButton(T("Info.Capa.Tirar"), folha);
	auto *linha = new QHBoxLayout();
	linha->addWidget(capa_, 1);
	linha->addWidget(semCapa);
	form->addRow(T("Info.Capa"), linha);
	rolagem->setWidget(folha);
	coluna->addWidget(rolagem, 1);

	lista_ = new QTreeWidget(this);
	lista_->setColumnCount(3);
	lista_->setHeaderHidden(true);
	lista_->setRootIsDecorated(false);
	lista_->setSelectionMode(QAbstractItemView::NoSelection);
	lista_->setFocusPolicy(Qt::NoFocus);
	lista_->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
	lista_->header()->setStretchLastSection(true);
	lista_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	lista_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	for (const char *nome : NOMES) {
		auto *item = new QTreeWidgetItem(lista_);
		item->setText(0, nome);
		item->setToolTip(0, T("Info.Marcar.Dica"));
	}
	coluna->addWidget(lista_);

	auto *barra = new QToolBar(this);
	barra->setIconSize(QSize(16, 16));
	barra->setFloatable(false);
	barra->setMovable(false);
	barra->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	ajustar_ = barra->addAction(T("Conta.Titulo"));
	ajustar_->setToolTip(T("Conta.Titulo"));
	barra->widgetForAction(ajustar_)->setProperty("class", "btn-tool");
	connect(ajustar_, &QAction::triggered, this, &PainelInfo::abrirContas);
	aplicar_ = new QPushButton(T("Info.Aplicar"), this);
	connect(aplicar_, &QPushButton::clicked, this, &PainelInfo::aplicar);
	auto *rodape = new QHBoxLayout();
	rodape->setContentsMargins(0, 0, 4, 0);
	rodape->addWidget(barra);
	rodape->addStretch(1);
	rodape->addWidget(aplicar_);
	coluna->addLayout(rodape);
	vestirBotoes();

	digitando_.setSingleShot(true);
	digitando_.setInterval(350);
	connect(&digitando_, &QTimer::timeout, this, &PainelInfo::sugerir);
	salvando_.setSingleShot(true);
	salvando_.setInterval(1500);
	connect(&salvando_, &QTimer::timeout, this, &PainelInfo::guardar);
	auto mexeu = [this] {
		if (carregado_ && !mexendo_)
			salvando_.start();
	};
	connect(titulo_, &QLineEdit::textChanged, this, mexeu);
	connect(titulo_, &QLineEdit::textChanged, this, &PainelInfo::atualizar);
	connect(categoria_, &QLineEdit::textChanged, this, mexeu);
	connect(categoria_, &QLineEdit::textEdited, this, [this] { digitando_.start(); });
	conferindo_.setSingleShot(true);
	conferindo_.setInterval(700);
	connect(&conferindo_, &QTimer::timeout, this, &PainelInfo::conferirJogo);
	connect(categoria_, &QLineEdit::textChanged, this, [this] {
		limparJogo(); // o que esta na tela era do nome anterior
		conferindo_.start();
	});
	connect(categoria_, &QLineEdit::editingFinished, this, [this] { conferindo_.start(); });
	connect(naKick_, &QComboBox::activated, this, &PainelInfo::escolherNaKick);
	connect(categoriaYouTube_, &QComboBox::currentIndexChanged, this, mexeu);
	connect(categoriaYouTube_, &QComboBox::currentIndexChanged, this, &PainelInfo::mostrarFicha);
	publico_.setInterval(120000);
	connect(&publico_, &QTimer::timeout, this, [this] {
		for (int i = 0; i < 2; i++)
			if (isVisible() && jogoEstado_[i] == Jogo::Achou)
				buscarFicha(i, jogoCategoria_[i]);
	});
	publico_.start();
	connect(descricao_, &QPlainTextEdit::textChanged, this, mexeu);
	connect(privacidade_, &QComboBox::currentIndexChanged, this, mexeu);
	connect(capa_, &QPushButton::clicked, this, &PainelInfo::escolherCapa);
	connect(semCapa, &QPushButton::clicked, this, [this, mexeu] {
		config_.capa.clear();
		mostrarCapa();
		mexeu();
	});
	connect(lista_, &QTreeWidget::itemChanged, this, [this, mexeu](QTreeWidgetItem *item, int c) {
		const int i = lista_->indexOfTopLevelItem(item);
		if (mexendo_ || c != 0 || i < 0)
			return;
		config_.marcadas[i] = item->checkState(0) == Qt::Checked;
		mexeu();
		atualizar();
	});
	connect(contas_, &Contas::mudou, this, &PainelInfo::atualizar);
	for (Conta *c : contas_->todas())
		connect(c, &Conta::abrir, this, [](const QUrl &pagina) { QDesktopServices::openUrl(pagina); });
	obs_frontend_add_event_callback(aoEvento, this);
	mostrarCapa();
	mostrarJogo();
	atualizar();
}

PainelInfo::~PainelInfo()
{
	encerrar();
}

void PainelInfo::encerrar()
{
	if (salvando_.isActive())
		guardar();
	salvando_.stop();
	digitando_.stop();
	conferindo_.stop();
	publico_.stop();
	vezJogo_++;
	qDeleteAll(findChildren<Conexao *>()); // capas ainda chegando
	carregado_ = false;
	obs_frontend_remove_event_callback(aoEvento, this);
}

void PainelInfo::aoEvento(enum obs_frontend_event e, void *dado)
{
	auto *p = static_cast<PainelInfo *>(dado);
	if (e == OBS_FRONTEND_EVENT_PROFILE_CHANGING) {
		if (p->salvando_.isActive())
			p->guardar();
		p->salvando_.stop();
		p->carregado_ = false;
	} else if (e == OBS_FRONTEND_EVENT_FINISHED_LOADING || e == OBS_FRONTEND_EVENT_PROFILE_CHANGED) {
		p->carregar();
	} else if (e == OBS_FRONTEND_EVENT_EXIT) {
		p->encerrar();
	}
}

void PainelInfo::carregar()
{
	mexendo_ = true;
	config_ = lerInfo();
	titulo_->setText(config_.titulo);
	categoria_->setText(config_.categoria);
	descricao_->setPlainText(config_.descricao);
	categoriaYouTube_->setCurrentIndex(qMax(0, categoriaYouTube_->findData(config_.categoriaYouTube)));
	privacidade_->setCurrentIndex(qMax(0, privacidade_->findData(config_.privacidade)));
	mexendo_ = false;
	for (int i = 0; i < 3; i++) {
		resultado_[i].clear();
		dica_[i].clear();
		enviando_[i] = falhou_[i] = false;
	}
	leuTwitch_ = false;
	carregado_ = true;
	jogoConferido_.clear();
	mostrarCapa();
	atualizar();
}

void PainelInfo::guardar()
{
	if (!carregado_)
		return;
	salvando_.stop();
	config_.titulo = titulo_->text().simplified();
	config_.categoria = categoria_->text().simplified();
	config_.descricao = descricao_->toPlainText();
	config_.categoriaYouTube = categoriaYouTube_->currentData().toString();
	config_.privacidade = privacidade_->currentData().toString();
	salvarInfo(config_);
}

void PainelInfo::atualizar()
{
	const QList<Conta *> contas = contas_->todas();
	bool pronto = false, ocupado = false;
	mexendo_ = true;
	for (int i = 0; i < 3; i++) {
		const Conta *c = contas[i];
		const bool ligada = c->estado() == Conta::Estado::Ligada;
		QTreeWidgetItem *item = lista_->topLevelItem(i);
		item->setCheckState(0, config_.marcadas[i] ? Qt::Checked : Qt::Unchecked);
		item->setText(1, ligada ? c->config().nome : QString());
		QString texto, dica;
		if (c->estado() == Conta::Estado::Vencida)
			texto = T("Info.Autorizar");
		else if (c->estado() == Conta::Estado::Autorizando)
			texto = T("Conta.Autorizando");
		else if (!ligada)
			texto = T("Info.SemConta");
		else if (enviando_[i])
			texto = T("Info.Enviando");
		else {
			texto = resultado_[i];
			dica = dica_[i];
		}
		item->setText(2, texto);
		item->setToolTip(2, dica.isEmpty() ? texto : texto + "\n" + dica);
		pronto |= ligada && config_.marcadas[i];
		ocupado |= enviando_[i];
	}
	lista_->setFixedHeight(lista_->sizeHintForRow(0) * 3 + 2 * lista_->frameWidth() + 4);
	mexendo_ = false;
	aplicar_->setEnabled(carregado_ && pronto && !ocupado && !titulo_->text().trimmed().isEmpty());
	aplicar_->setToolTip(!pronto ? T("Info.Aplicar.SemConta") : titulo_->text().trimmed().isEmpty() ? T("Info.Aplicar.SemTitulo") : QString());

	if (carregado_ && !conferindo_.isActive())
		conferindo_.start(); // uma conta pode ter sido ligada agora

	// Primeira vez: comeca com o que ja esta na Twitch
	if (carregado_ && !leuTwitch_ && contas_->twitch.estado() == Conta::Estado::Ligada) {
		leuTwitch_ = true;
		if (titulo_->text().isEmpty() && categoria_->text().isEmpty())
			lerTwitch(contas_->twitch, [this](const QString &t, const QString &c) {
				if (titulo_->text().isEmpty() && categoria_->text().isEmpty()) {
					titulo_->setText(t);
					categoria_->setText(c);
				}
			});
	}
}

void PainelInfo::aplicar()
{
	if (!aplicar_->isEnabled())
		return;
	guardar();
	const ConfigInfo info = config_;
	const QList<Conta *> contas = contas_->todas();
	for (int i = 0; i < 3; i++) {
		resultado_[i].clear();
		dica_[i].clear();
		enviando_[i] = info.marcadas[i] && contas[i]->estado() == Conta::Estado::Ligada;
	}
	const bool enviar[3] = {enviando_[0], enviando_[1], enviando_[2]};
	auto fim = [this](int i) {
		return [this, i](const Resultado &r) {
			enviando_[i] = false;
			falhou_[i] = !r.ok;
			resultado_[i] = r.ok ? T(r.chave) + QTime::currentTime().toString(" HH:mm") : T(r.chave);
			dica_[i] = r.detalhe;
			blog(LOG_INFO, "[squelch-panel] informacoes %d: %s %s", i, r.chave.toUtf8().constData(), r.detalhe.toUtf8().constData());
			atualizar();
		};
	};
	atualizar();
	if (enviar[0])
		aplicarTwitch(contas_->twitch, info, fim(0));
	if (enviar[1])
		aplicarKick(contas_->kick, info, fim(1));
	if (enviar[2]) {
		QString chave;
		for (const ConfigDestino &d : lerDestinos())
			if (d.servidor.contains("youtube.com", Qt::CaseInsensitive) && !d.chave.isEmpty())
				chave = d.chave;
		aplicarYouTube(contas_->youtube, info, chave, capaEnviada_, fim(2));
	}
}

void PainelInfo::sugerir()
{
	const QString texto = categoria_->text().simplified();
	Conta *c = contas_->twitch.estado() == Conta::Estado::Ligada ? &contas_->twitch : contas_->kick.estado() == Conta::Estado::Ligada ? &contas_->kick : nullptr;
	if (!c || texto.size() < 3)
		return;
	procurarCategorias(*c, texto, [this, c, texto](int codigo, const QList<Categoria> &lista) {
		if (codigo != 200 || categoria_->text().simplified() != texto || !categoria_->hasFocus())
			return;
		QStringList nomes;
		const int de = c->plataforma == Plataforma::Twitch ? 0 : 1;
		int fichas = 0;
		for (const Categoria &k : lista) {
			nomes << k.nome;
			if (k.nome.contains(texto, Qt::CaseInsensitive) && fichas++ < 10) // so as que a lista mostra
				buscarFicha(de, k);
		}
		static_cast<QStringListModel *>(sugestoes_->model())->setStringList(nomes);
		sugestoes_->setCompletionPrefix(categoria_->text());
		if (!nomes.contains(texto, Qt::CaseInsensitive))
			sugestoes_->complete();
	});
}

void PainelInfo::limparJogo()
{
	const bool vazio = categoria_->text().trimmed().isEmpty();
	const Conta *const contas[2] = {&contas_->twitch, &contas_->kick};
	vezJogo_++;
	jogoConferido_.clear();
	parecidosKick_.clear();
	for (int i = 0; i < 2; i++) {
		jogoAchado_[i].clear();
		jogoEstado_[i] = vazio || contas[i]->estado() != Conta::Estado::Ligada ? Jogo::Nada : Jogo::Procurando;
	}
	mostrarJogo();
}

void PainelInfo::conferirJogo()
{
	if (!carregado_ || sugestoes_->popup()->isVisible()) // com a lista aberta a pessoa ainda esta escolhendo
		return;
	const QString nome = categoria_->text().simplified();
	Conta *const contas[2] = {&contas_->twitch, &contas_->kick};
	QString marca = nome.toLower();
	for (const Conta *c : contas)
		marca += c->estado() == Conta::Estado::Ligada ? "|1" : "|0";
	if (marca == jogoConferido_)
		return;
	limparJogo();
	jogoConferido_ = marca;
	const int vez = vezJogo_;
	for (int i = 0; i < 2; i++) {
		if (jogoEstado_[i] != Jogo::Procurando)
			continue;
		conferirCategoria(*contas[i], i == 1 ? config_.naKick(nome) : nome, [this, i, vez](int codigo, const Categoria &achada, const QList<Categoria> &parecidas) {
			if (vez != vezJogo_)
				return;
			jogoEstado_[i] = codigo != 200 ? Jogo::SemResposta : achada.nome.isEmpty() ? Jogo::NaoAchou : Jogo::Achou;
			jogoAchado_[i] = achada.nome;
			jogoCategoria_[i] = achada;
			if (jogoEstado_[i] == Jogo::Achou)
				buscarFicha(i, achada);
			if (codigo != 200)
				jogoConferido_.clear(); // tenta de novo na proxima mudanca
			if (i == 1)
				for (const Categoria &k : parecidas)
					parecidosKick_ << k.nome;
			mostrarJogo();
		});
	}
}

const Ficha *PainelInfo::ficha(int plataforma, const QString &nome) const
{
	const auto f = fichas_[plataforma].constFind(chaveJogo(nome));
	return f == fichas_[plataforma].constEnd() ? nullptr : &f.value();
}

void PainelInfo::buscarFicha(int plataforma, const Categoria &k)
{
	auto &fichas = fichas_[plataforma];
	const QString chave = chaveJogo(k.nome);
	if (fichas.size() > 300 && !fichas.contains(chave))
		fichas.clear();
	Ficha &f = fichas[chave];
	const bool pedirCapa = !f.capaPedida && !k.capa.isEmpty();
	const bool pedirPublico = !f.publicoPedido && (!f.idade.isValid() || f.idade.elapsed() > 110000);
	f.capaPedida |= pedirCapa;
	f.publicoPedido |= pedirPublico;
	if (pedirCapa)
		baixarCapa(this, k.capa, [this, plataforma, chave](const QImage &imagem) {
			const auto a = fichas_[plataforma].find(chave);
			if (a == fichas_[plataforma].end() || imagem.isNull())
				return;
			a->capa = QPixmap::fromImage(imagem.scaledToHeight(144, Qt::SmoothTransformation));
			fichaMudou();
		});
	if (pedirPublico)
		contarPublico(plataforma == 0 ? contas_->twitch : contas_->kick, k.id, [this, plataforma, chave](qint64 total, bool parcial) {
			const auto a = fichas_[plataforma].find(chave);
			if (a == fichas_[plataforma].end())
				return;
			a->publicoPedido = false;
			a->idade.start();
			a->publico = total;
			a->parcial = parcial;
			fichaMudou();
		});
}

void PainelInfo::fichaMudou()
{
	if (sugestoes_->popup()->isVisible())
		static_cast<QAbstractItemView *>(sugestoes_->popup())->viewport()->update();
	mostrarFicha();
}

void PainelInfo::mostrarFicha()
{
	QStringList partes;
	QPixmap capa;
	for (int i = 0; i < 2; i++) {
		const Jogo e = jogoEstado_[i];
		if (e == Jogo::Nada)
			continue;
		const bool escolher = i == 1 && e == Jogo::NaoAchou && !parecidosKick_.isEmpty();
		const Ficha *f = e == Jogo::Achou ? ficha(i, jogoAchado_[i]) : nullptr;
		const QString publico = textoPublico(f);
		if (f && capa.isNull())
			capa = f->capa;
		partes << QString("%1: %2").arg(NOMES[i], e == Jogo::Achou ? jogoAchado_[i] + (publico.isEmpty() ? QString() : ", " + publico)
							  : T(e == Jogo::Procurando ? "Info.Jogo.Procurando"
							      : e == Jogo::SemResposta ? "Info.Jogo.SemResposta"
							      : escolher ? "Info.Jogo.EscolhaAbaixo"
									 : "Info.Jogo.NaoAchei"));
	}
	ConfigInfo agora;
	agora.categoria = categoria_->text().simplified();
	agora.categoriaYouTube = categoriaYouTube_->currentData().toString();
	if (!agora.categoria.isEmpty() && contas_->youtube.estado() == Conta::Estado::Ligada)
		partes << QString("%1: %2").arg(NOMES[2], T("Info.CatYouTube." + categoriaYouTube(agora)));
	jogo_->setText(partes.join("\n"));
	capaJogo_->setPixmap(capa);
	capaJogo_->setVisible(!capa.isNull());
	form_->setRowVisible(quadroJogo_, !partes.isEmpty());
}

void PainelInfo::mostrarJogo()
{
	mostrarFicha();

	// So aparece quando a Kick usa outro nome para o mesmo jogo
	const QString nome = categoria_->text().simplified();
	const bool lembrado = jogoEstado_[1] == Jogo::Achou && config_.naKick(nome) != nome;
	naKick_->clear();
	naKick_->addItem(T(lembrado ? "Info.Jogo.Outro" : "Info.Jogo.Escolher"));
	naKick_->addItems(lembrado ? QStringList{jogoAchado_[1]} : parecidosKick_);
	naKick_->setCurrentIndex(lembrado ? 1 : 0);
	form_->setRowVisible(naKick_, lembrado || (jogoEstado_[1] == Jogo::NaoAchou && !parecidosKick_.isEmpty()));
}

void PainelInfo::escolherNaKick(int linha)
{
	const QString nome = categoria_->text().simplified();
	const bool lembrado = config_.naKick(nome) != nome;
	if (!carregado_ || nome.isEmpty() || (linha == 0) != lembrado)
		return; // nada mudou
	config_.lembrarNaKick(nome, linha == 0 ? QString() : naKick_->itemText(linha));
	guardar();
	jogoConferido_.clear();
	QMetaObject::invokeMethod(this, &PainelInfo::conferirJogo, Qt::QueuedConnection); // refaz a lista fora do clique nela
}

void PainelInfo::escolherCapa()
{
	const QString arquivo = QFileDialog::getOpenFileName(this, T("Info.Capa"), config_.capa, T("Info.Capa.Tipos") + " (*.png *.jpg *.jpeg)");
	if (arquivo.isEmpty())
		return;
	QImageReader leitor(arquivo);
	leitor.setDecideFormatFromContent(true);
	if ((leitor.format() != "png" && leitor.format() != "jpeg") || QFileInfo(arquivo).size() > 50 * 1024 * 1024) {
		QMessageBox::warning(this, T("Info.Titulo"), T("Info.Capa.Invalida"));
		return;
	}
	config_.capa = arquivo;
	mostrarCapa();
	guardar();
}

void PainelInfo::mostrarCapa()
{
	const QString nome = QFileInfo(config_.capa).fileName();
	capa_->setText(nome.isEmpty() ? T("Info.Capa.Escolher") : nome.size() > 28 ? nome.left(12) + QChar(0x2026) + nome.right(14) : nome);
	capa_->setToolTip(config_.capa);
}

void PainelInfo::vestirBotoes()
{
	ajustar_->setIcon(desenharBotao(Icone::Configurar, palette().color(QPalette::ButtonText)));
}

void PainelInfo::changeEvent(QEvent *e)
{
	QWidget::changeEvent(e);
	if (ajustar_ && (e->type() == QEvent::PaletteChange || e->type() == QEvent::StyleChange))
		vestirBotoes();
}

void PainelInfo::abrirContas()
{
	if (!carregado_)
		return;
	QDialog janela(this);
	janela.setWindowTitle(T("Conta.Titulo"));
	janela.setMinimumWidth(520);
	auto *coluna = new QVBoxLayout(&janela);
	auto *abas = new QTabWidget(&janela);
	coluna->addWidget(abas);

	const QList<Conta *> contas = contas_->todas();
	for (int i = 0; i < 3; i++) {
		Conta *c = contas[i];
		const QString nome = NOMES[i];
		auto *aba = new QWidget(abas);
		auto *form = new QFormLayout(aba);
		// Na Twitch o app ja vem pronto: nada a cadastrar
		const bool pronto = c->plataforma == Plataforma::Twitch && !c->config().app.isEmpty() && c->config().app == enderecos().twitchApp;
		auto *passos = new QLabel(T(pronto ? QString("Conta.Pronto") : "Conta.Passos." + nome).replace("\\n", "\n"), aba);
		passos->setWordWrap(true);
		passos->setTextInteractionFlags(Qt::TextSelectableByMouse);
		form->addRow(passos);

		auto *paginas = new QHBoxLayout();
		auto pagina = [&](const char *texto, const char *endereco) {
			auto *b = new QPushButton(T(texto), aba);
			connect(b, &QPushButton::clicked, &janela, [endereco] { QDesktopServices::openUrl(QUrl(endereco)); });
			paginas->addWidget(b);
		};
		if (pronto) {
		} else if (c->plataforma == Plataforma::Twitch) {
			pagina("Conta.AbrirPagina", "https://dev.twitch.tv/console/apps/create");
		} else if (c->plataforma == Plataforma::Kick) {
			pagina("Conta.AbrirPagina", "https://kick.com/settings/developer");
			auto *copiar = new QPushButton(T("Conta.CopiarRetorno"), aba);
			connect(copiar, &QPushButton::clicked, &janela, [] { QApplication::clipboard()->setText(RETORNO_KICK); });
			paginas->addWidget(copiar);
		} else {
			pagina("Conta.AbrirPagina", "https://console.cloud.google.com/auth/overview/personal");
			pagina("Conta.AbrirApi", "https://console.cloud.google.com/apis/library/youtube.googleapis.com");
		}
		form->addRow(paginas);

		auto *app = new QLineEdit(c->config().app, aba);
		if (pronto)
			app->hide();
		else
			form->addRow(T("Conta.App"), app);
		QLineEdit *segredo = nullptr;
		if (c->precisaSegredo()) {
			segredo = new QLineEdit(c->config().segredo, aba);
			segredo->setEchoMode(QLineEdit::Password);
			form->addRow(T("Conta.Segredo"), segredo);
		}
		auto *estado = new QLabel(aba);
		estado->setWordWrap(true);
		form->addRow(T("Coluna.Estado"), estado);
		auto *ligar = new QPushButton(aba);
		form->addRow(QString(), ligar);

		auto mostrar = [=] {
			const bool vazio = app->text().trimmed().isEmpty() || (segredo && segredo->text().trimmed().isEmpty());
			const auto e = c->estado();
			const bool ligada = e == Conta::Estado::Ligada, esperando = e == Conta::Estado::Autorizando;
			app->setEnabled(!ligada && !esperando);
			if (segredo)
				segredo->setEnabled(!ligada && !esperando);
			ligar->setText(T(ligada ? "Conta.Desligar" : esperando ? "Conta.Cancelar" : "Conta.Autorizar"));
			ligar->setEnabled(ligada || esperando || !vazio);
			QString t = ligada ? T("Conta.LigadaComo").arg(c->config().nome)
				    : esperando ? (c->codigo().isEmpty() ? T("Conta.NoNavegador") : T("Conta.Codigo").arg(c->codigo()))
				    : !c->erro().isEmpty() ? T(c->erro())
				    : e == Conta::Estado::Vencida ? T("Conta.Vencida")
								  : T("Conta.Falta");
			estado->setText(t);
		};
		connect(app, &QLineEdit::textChanged, &janela, mostrar);
		if (segredo)
			connect(segredo, &QLineEdit::textChanged, &janela, mostrar);
		connect(c, &Conta::mudou, &janela, mostrar);
		connect(ligar, &QPushButton::clicked, &janela, [=] {
			if (c->estado() == Conta::Estado::Ligada) {
				c->desligar();
			} else if (c->estado() == Conta::Estado::Autorizando) {
				c->cancelar();
			} else {
				c->definirApp(app->text().trimmed(), segredo ? segredo->text().trimmed() : QString());
				c->autorizar();
			}
		});
		mostrar();
		abas->addTab(aba, nome);
	}
	auto *botoes = new QDialogButtonBox(QDialogButtonBox::Close, &janela);
	coluna->addWidget(botoes);
	connect(botoes, &QDialogButtonBox::rejected, &janela, &QDialog::reject);
	janela.exec();
}
