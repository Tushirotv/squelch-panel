#include "painelchat.hpp"
#include "sobreposicao.hpp"
#include "icones.hpp"
#include "contas.hpp"
#include <obs-module.h>
#include <QAction>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontComboBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QTextBlock>
#include <QTextEdit>
#include <QToolBar>
#include <QVBoxLayout>
#include <functional>

static QString T(const char *chave)
{
	return QString::fromUtf8(obs_module_text(chave));
}

static QString nomeIcone(Plataforma p)
{
	return QString("icone:%1").arg(int(p));
}

struct Etiqueta : QTextBlockUserData {
	Plataforma plataforma;
	QString id, usuario;
	bool riscada = false;
};

PainelChat::PainelChat(Contas *contas, QWidget *pai)
	: QWidget(pai), twitch_(this), kick_(this), contas_(contas), youtube_(&contas->youtube, this)
{
	youtube_.transmitindo = [] { return obs_frontend_streaming_active(); };
	connect(contas_, &Contas::mudou, this, &PainelChat::cuidarYouTube);

	auto *coluna = new QVBoxLayout(this);
	coluna->setContentsMargins(0, 0, 0, 0);
	coluna->setSpacing(0);

	texto_ = new QTextEdit(this);
	texto_->setReadOnly(true);
	texto_->setUndoRedoEnabled(false);
	texto_->setTextInteractionFlags(Qt::TextSelectableByMouse);
	texto_->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
	texto_->setPlaceholderText(T("Chat.Vazio"));
	guardarIcones();
	coluna->addWidget(texto_);

	descer_ = new QPushButton(this);
	descer_->hide();
	connect(descer_, &QPushButton::clicked, this, &PainelChat::irParaTopo);
	rolagem_ = new QPropertyAnimation(texto_->verticalScrollBar(), "value", this);
	rolagem_->setDuration(180);
	rolagem_->setEasingCurve(QEasingCurve::OutCubic);
	connect(texto_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
		if (rolagem_->state() == QAbstractAnimation::Running)
			return;
		seguir_ = noTopo();
		if (seguir_) {
			novas_ = 0;
			descer_->hide();
		}
	});

	coluna->insertWidget(0, descer_); // o aviso fica no alto, onde as novas entram

	auto *barra = new QToolBar(this);
	barra->setIconSize(QSize(16, 16));
	barra->setFloatable(false);
	barra->setMovable(false);
	auto botao = [&](const char *texto, const char *classe, bool marca) {
		QAction *a = barra->addAction(T(texto));
		a->setToolTip(T(texto));
		a->setCheckable(marca);
		barra->widgetForAction(a)->setProperty("class", classe);
		return a;
	};
	ajustar_ = botao("Chat.Configurar", "btn-tool", false);
	connect(ajustar_, &QAction::triggered, this, &PainelChat::configurar);
	limpar_ = botao("Chat.Limpar", "btn-tool", false);
	connect(limpar_, &QAction::triggered, this, &PainelChat::limparTudo);
	barra->addSeparator();
	sobrepor_ = botao("Sobre.Mostrar", "btn-tool", true);
	mover_ = botao("Sobre.Mover", "btn-tool", true);
	mover_->setEnabled(false);
	vestirBotoes();
	connect(sobrepor_, &QAction::toggled, this, [this](bool sim) {
		mover_->setEnabled(sim);
		if (!sim)
			mover_->setChecked(false);
		if (!carregado_ || config_.sobre.ligado == sim)
			return;
		config_.sobre.ligado = sim;
		salvarChat(config_);
		aplicarSobre();
	});
	connect(mover_, &QAction::toggled, this, [this](bool sim) {
		if (sobre_)
			sobre_->mover(sim);
	});
	barra->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	estado_ = new QLabel(this);
	estado_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	estado_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); // cede espaco aos botoes
	auto *rodape = new QHBoxLayout();
	rodape->setContentsMargins(0, 0, 6, 0);
	rodape->addWidget(barra);
	rodape->addWidget(estado_, 1);
	coluna->addLayout(rodape);

	for (Chat *c : {static_cast<Chat *>(&twitch_), static_cast<Chat *>(&kick_), static_cast<Chat *>(&youtube_)}) {
		connect(c, &Chat::mudou, this, &PainelChat::atualizarEstado);
		connect(c, &Chat::mensagem, this, &PainelChat::chegou);
		connect(c, &Chat::apagada, this, [this](Plataforma p, const QString &id) {
			if (id.isEmpty())
				return;
			riscar([&](const Etiqueta &e) { return e.plataforma == p && e.id == id; });
			if (sobre_)
				sobre_->apagar(p, id);
		});
		connect(c, &Chat::autorApagado, this, [this](Plataforma p, const QString &usuario) {
			if (usuario.isEmpty())
				return;
			riscar([&](const Etiqueta &e) { return e.plataforma == p && e.usuario == usuario; });
			if (sobre_)
				sobre_->apagarAutor(p, usuario);
		});
		connect(c, &Chat::limpo, this, [this](Plataforma p) {
			riscar([&](const Etiqueta &e) { return e.plataforma == p; });
			if (sobre_)
				sobre_->limpar(p);
		});
	}
	obs_frontend_add_event_callback(aoEvento, this);
	atualizarEstado();
}

// clear() apaga os recursos do documento, por isso e chamado de novo depois de limpar
void PainelChat::guardarIcones()
{
	for (Plataforma p : {Plataforma::Twitch, Plataforma::Kick, Plataforma::YouTube}) {
		QImage i(42, 42, QImage::Format_ARGB32_Premultiplied); // 3x, para telas com escala
		i.fill(Qt::transparent);
		QPainter pintor(&i);
		desenharIcone(pintor, p, QRectF(0, 0, 42, 42), false);
		pintor.end();
		texto_->document()->addResource(QTextDocument::ImageResource, QUrl(nomeIcone(p)), i);
	}
}

void PainelChat::vestirBotoes()
{
	const QColor cor = palette().color(QPalette::ButtonText);
	ajustar_->setIcon(desenharBotao(Icone::Configurar, cor));
	limpar_->setIcon(desenharBotao(Icone::LimparChat, cor));
	sobrepor_->setIcon(desenharBotao(Icone::SobreJogo, cor));
	mover_->setIcon(desenharBotao(Icone::Mouse, cor));
}

void PainelChat::changeEvent(QEvent *e)
{
	QWidget::changeEvent(e);
	if (mover_ && (e->type() == QEvent::PaletteChange || e->type() == QEvent::StyleChange))
		vestirBotoes();
}

PainelChat::~PainelChat()
{
	encerrar();
}

void PainelChat::encerrar()
{
	obs_frontend_remove_event_callback(aoEvento, this);
	carregado_ = false;
	twitch_.desligar();
	kick_.desligar();
	youtube_.desligar();
	delete sobre_;
}

void PainelChat::aoEvento(enum obs_frontend_event e, void *dado)
{
	auto *p = static_cast<PainelChat *>(dado);
	if (e == OBS_FRONTEND_EVENT_FINISHED_LOADING || e == OBS_FRONTEND_EVENT_PROFILE_CHANGED) {
		p->carregar();
	} else if (e == OBS_FRONTEND_EVENT_STREAMING_STARTED) {
		p->cuidarYouTube();
	} else if (e == OBS_FRONTEND_EVENT_EXIT) {
		p->encerrar();
		p->contas_->encerrar();
		Conexao::encerrarTudo();
	}
}

// O chat do YouTube acompanha a transmissao; quando ela acaba, ele mesmo se desliga
void PainelChat::cuidarYouTube()
{
	const bool pode = carregado_ && contas_->youtube.estado() == Conta::Estado::Ligada;
	const bool parado = youtube_.estado() == Chat::Estado::Desligado;
	if (!pode && !parado)
		youtube_.desligar();
	else if (pode && parado && obs_frontend_streaming_active())
		youtube_.ligar("conta");
}

void PainelChat::carregar()
{
	youtube_.desligar();
	config_ = lerChat();
	carregado_ = true;
	twitch_.ligar(config_.twitch);
	kick_.ligar(config_.kick);
	aplicarLetra();
	sobrepor_->setChecked(config_.sobre.ligado);
	aplicarSobre();
	cuidarYouTube();
	atualizarEstado();
}

// O tema do OBS define a fonte por folha de estilo; uma regra propria vale mais que setFont
void PainelChat::aplicarLetra()
{
	texto_->setStyleSheet(config_.letraPainel > 0 ? QString("QTextEdit { font-size: %1px; }").arg(config_.letraPainel) : QString());
}

void PainelChat::aplicarSobre()
{
	if (config_.sobre.ligado && !sobre_) {
		sobre_ = new Sobreposicao(nullptr);
		connect(sobre_, &Sobreposicao::posicionada, this, [this](QRect a) {
			config_.sobre.area = a;
			salvarChat(config_);
		});
	}
	if (sobre_)
		sobre_->configurar(config_.sobre);
}

void PainelChat::atualizarEstado()
{
	QStringList partes, dicas;
	bool algum = false;
	for (const Chat *c : {static_cast<const Chat *>(&twitch_), static_cast<const Chat *>(&kick_), static_cast<const Chat *>(&youtube_)}) {
		const char *chave = nullptr;
		switch (c->estado()) {
		case Chat::Estado::Desligado:
			continue;
		case Chat::Estado::Conectando:
			chave = "Chat.Conectando";
			break;
		case Chat::Estado::Ligado:
			chave = "Chat.Ligado";
			break;
		case Chat::Estado::Reconectando:
			chave = "Chat.Reconectando";
			break;
		case Chat::Estado::CanalInvalido:
			chave = "Chat.CanalInvalido";
			break;
		case Chat::Estado::SemCota:
			chave = "Chat.SemCota";
			break;
		}
		algum = true;
		const QString nome = c->plataforma == Plataforma::Twitch ? "Twitch" : c->plataforma == Plataforma::Kick ? "Kick" : "YouTube";
		dicas << nome + ": " + T(chave);
		if (c->estado() != Chat::Estado::Ligado)
			partes << nome + ": " + T(chave);
	}
	estado_->setText(!algum ? T("Chat.SemCanal") : partes.isEmpty() ? T("Chat.TudoLigado") : partes.join("  "));
	estado_->setToolTip(dicas.join("\n"));
}

bool PainelChat::noTopo() const
{
	return texto_->verticalScrollBar()->value() <= 4;
}

void PainelChat::irParaTopo()
{
	QScrollBar *b = texto_->verticalScrollBar();
	rolagem_->stop();
	if (isVisible() && b->value() < 600) {
		rolagem_->setStartValue(b->value());
		rolagem_->setEndValue(0);
		rolagem_->start();
	} else {
		b->setValue(0);
	}
	seguir_ = true;
	novas_ = 0;
	descer_->hide();
}

void PainelChat::chegou(const Mensagem &m)
{
	const bool seguir = seguir_;
	QScrollBar *b = texto_->verticalScrollBar();
	// Linha que esta no alto da tela: o cursor acompanha o texto quando algo entra antes dele
	const QTextCursor ancora = texto_->cursorForPosition(QPoint(2, 2));
	const int altura = texto_->cursorRect(ancora).top();
	const QColor fundo = texto_->palette().color(QPalette::Base), normal = texto_->palette().color(QPalette::Text);

	QTextDocument *doc = texto_->document();
	QTextCursor c(doc);
	c.beginEditBlock();
	if (!doc->isEmpty()) {
		// Ao abrir uma linha no alto, a etiqueta da antiga primeira pode ficar na linha nova: devolve
		const auto *velha = static_cast<Etiqueta *>(doc->firstBlock().userData());
		Etiqueta *copia = velha ? new Etiqueta(*velha) : nullptr;
		c.insertBlock();
		doc->firstBlock().next().setUserData(copia);
		c.movePosition(QTextCursor::Start);
	}
	QTextBlockFormat bloco;
	bloco.setBottomMargin(3);
	c.setBlockFormat(bloco);

	QTextCharFormat autor, corpo;
	autor.setForeground(corLegivel(m.cor, fundo));
	autor.setFontWeight(QFont::Bold);
	corpo.setForeground(normal);
	if (m.evento)
		corpo.setFontWeight(QFont::Bold);
	QTextImageFormat icone;
	icone.setName(nomeIcone(m.plataforma));
	icone.setWidth(14);
	icone.setHeight(14);
	icone.setVerticalAlignment(QTextCharFormat::AlignMiddle);
	c.insertImage(icone);
	c.insertText(" ", corpo);
	if (!m.evento)
		c.insertText(m.autor + (m.dono ? T("Chat.Dono") : m.mod ? T("Chat.Mod") : QString()) + ": ", autor);
	c.insertText(m.texto, corpo);

	auto *e = new Etiqueta;
	e->plataforma = m.plataforma;
	e->id = m.id;
	e->usuario = m.usuario;
	c.block().setUserData(e);
	while (doc->blockCount() > 400) {
		QTextCursor fim(doc->lastBlock());
		fim.movePosition(QTextCursor::EndOfBlock);
		fim.movePosition(QTextCursor::PreviousBlock, QTextCursor::KeepAnchor);
		fim.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
		fim.removeSelectedText();
	}
	c.endEditBlock();

	b->setValue(b->value() + texto_->cursorRect(ancora).top() - altura); // o que estava na tela continua no lugar
	if (seguir) {
		irParaTopo();
	} else {
		novas_++;
		descer_->setText(T("Chat.Novas").arg(novas_));
		descer_->show();
	}
	if (sobre_ && config_.sobre.ligado)
		sobre_->adicionar(m);
}

template<typename F> void PainelChat::riscar(F qual)
{
	for (QTextBlock b = texto_->document()->begin(); b.isValid(); b = b.next()) {
		auto *e = static_cast<Etiqueta *>(b.userData());
		if (!e || e->riscada || !qual(*e))
			continue;
		e->riscada = true;
		QTextCursor c(b);
		c.movePosition(QTextCursor::NextCharacter, QTextCursor::MoveAnchor, 2); // mantem o icone
		c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
		QTextCharFormat f;
		f.setForeground(texto_->palette().color(QPalette::Disabled, QPalette::Text));
		c.insertText(T("Chat.Removida"), f);
	}
}

void PainelChat::limparTudo()
{
	texto_->clear();
	guardarIcones();
	novas_ = 0;
	descer_->hide();
	if (sobre_)
		sobre_->limpar();
}

void PainelChat::configurar()
{
	if (!carregado_)
		return;
	QDialog janela(this);
	janela.setWindowTitle(T("Chat.Configurar"));
	janela.setMinimumWidth(420);
	auto *form = new QFormLayout(&janela);
	auto *twitch = new QLineEdit(config_.twitch, &janela);
	auto *kick = new QLineEdit(config_.kick, &janela);
	twitch->setPlaceholderText(T("Chat.Canal.Dica"));
	kick->setPlaceholderText(T("Chat.Canal.Dica"));
	auto numero = [&](int valor, int minimo, int maximo, const char *sufixo) {
		auto *n = new QSpinBox(&janela);
		n->setRange(minimo, maximo);
		n->setValue(valor);
		n->setSuffix(T(sufixo));
		return n;
	};
	auto *painel = numero(config_.letraPainel, 0, 48, "Sobre.Px");
	painel->setSpecialValueText(T("Chat.LetraTema"));
	auto *fundo = numero(config_.sobre.fundo, 0, 100, "Sobre.Porcento");
	auto *sumir = numero(config_.sobre.sumir, 0, 600, "Sobre.Segundos");
	auto *contorno = numero(config_.sobre.contorno, 0, 6, "Sobre.Px");
	sumir->setSpecialValueText(T("Sobre.Nunca"));

	// Fonte, tamanho e espessura; a lista de espessuras mostra so as que a fonte tem
	struct Campos {
		QFontComboBox *fonte;
		QSpinBox *tamanho;
		QComboBox *peso;
		EstiloTexto ler() const { return {fonte->currentFont().family(), tamanho->value(), peso->currentData().toInt()}; }
	};
	std::function<void()> mostrar;
	auto campos = [&](const EstiloTexto &e, const char *rotulo) {
		Campos c{new QFontComboBox(&janela), numero(e.tamanho, 8, 96, "Sobre.Px"), new QComboBox(&janela)};
		QComboBox *peso = c.peso;
		auto listar = [peso](const QString &familia, int querido) {
			QMap<int, QString> pesos;
			for (const QString &estilo : QFontDatabase::styles(familia))
				if (!QFontDatabase::italic(familia, estilo) && !pesos.contains(QFontDatabase::weight(familia, estilo)))
					pesos.insert(QFontDatabase::weight(familia, estilo), estilo);
			if (pesos.isEmpty())
				pesos.insert(400, "Regular");
			peso->clear();
			int melhor = 0;
			for (auto p = pesos.cbegin(); p != pesos.cend(); ++p) {
				peso->addItem(p.value(), p.key());
				if (qAbs(p.key() - querido) < qAbs(peso->itemData(melhor).toInt() - querido))
					melhor = peso->count() - 1;
			}
			peso->setCurrentIndex(melhor);
		};
		c.fonte->setEditable(true);
		c.fonte->setCurrentFont(QFont(e.fonte));
		listar(c.fonte->currentFont().family(), e.peso);
		c.fonte->setMinimumWidth(170);
		auto *linha = new QHBoxLayout();
		linha->addWidget(c.fonte, 1);
		linha->addWidget(c.tamanho);
		linha->addWidget(c.peso);
		form->addRow(T(rotulo), linha);
		connect(c.fonte, &QFontComboBox::currentFontChanged, &janela, [listar, peso, &mostrar](const QFont &f) {
			listar(f.family(), peso->currentData().toInt());
			mostrar();
		});
		connect(c.tamanho, &QSpinBox::valueChanged, &janela, [&mostrar] { mostrar(); });
		connect(c.peso, &QComboBox::activated, &janela, [&mostrar] { mostrar(); });
		return c;
	};
	form->addRow(T("Chat.CanalTwitch"), twitch);
	form->addRow(T("Chat.CanalKick"), kick);
	form->addRow(T("Chat.LetraPainel"), painel);
	auto *titulo = new QLabel(T("Sobre.Titulo"), &janela);
	QFont negrito = titulo->font();
	negrito.setBold(true);
	titulo->setFont(negrito);
	form->addRow(titulo);
	const Campos cNome = campos(config_.sobre.nome, "Sobre.Nome"), cTexto = campos(config_.sobre.texto, "Sobre.Texto");
	form->addRow(T("Sobre.Contorno"), contorno);
	form->addRow(T("Sobre.Fundo"), fundo);
	form->addRow(T("Sobre.Sumir"), sumir);
	auto *amostra = new QLabel(&janela);
	amostra->setMinimumSize(610, 130);
	form->addRow(amostra);

	// Amostra na janela e, se o chat transparente estiver ligado, tambem nele
	auto ler = [&] {
		ConfigSobre s = config_.sobre;
		s.nome = cNome.ler();
		s.texto = cTexto.ler();
		s.contorno = contorno->value();
		s.fundo = fundo->value();
		s.sumir = sumir->value();
		return s;
	};
	mostrar = [&] {
		const ConfigSobre s = ler();
		const qreal dpr = janela.devicePixelRatioF();
		Mensagem a, b;
		a.autor = "Falcon";
		a.cor = QColor(0xFF, 0x7F, 0x50);
		a.texto = T("Sobre.Amostra1");
		b.plataforma = Plataforma::Kick;
		b.autor = "nomad_7";
		b.cor = QColor(0x75, 0xFD, 0x46);
		b.texto = T("Sobre.Amostra2");
		qreal h1 = 0, h2 = 0;
		const QPixmap p1 = desenharMensagem(a, s, 610, dpr, h1), p2 = desenharMensagem(b, s, 610, dpr, h2);
		QPixmap tudo(QSize(610, qBound(130, int(h1 + h2) + 34, 300)) * dpr);
		tudo.setDevicePixelRatio(dpr);
		tudo.fill(QColor(74, 80, 66));
		QPainter p(&tudo);
		p.fillRect(QRect(0, 0, 610, 300), QColor(12, 12, 12, s.fundo * 255 / 100));
		p.drawPixmap(0, 2, p1);
		p.drawPixmap(0, int(h1) + 12, p2);
		p.end();
		amostra->setPixmap(tudo);
		if (sobre_ && s.ligado)
			sobre_->configurar(s);
	};
	for (QSpinBox *n : {contorno, fundo, sumir})
		connect(n, &QSpinBox::valueChanged, &janela, [&mostrar] { mostrar(); });
	mostrar();
	auto *botoes = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &janela);
	form->addRow(botoes);
	connect(botoes, &QDialogButtonBox::accepted, &janela, &QDialog::accept);
	connect(botoes, &QDialogButtonBox::rejected, &janela, &QDialog::reject);
	const bool aceito = janela.exec() == QDialog::Accepted;
	if (!carregado_)
		return;
	if (!aceito) {
		aplicarSobre(); // desfaz o que a amostra mudou
		return;
	}

	const QString t = twitch->text().trimmed(), k = kick->text().trimmed();
	const bool mudouT = t != config_.twitch || twitch_.estado() == Chat::Estado::CanalInvalido;
	const bool mudouK = k != config_.kick || kick_.estado() == Chat::Estado::CanalInvalido;
	config_.twitch = t;
	config_.kick = k;
	const ConfigSobre novo = ler();
	config_.sobre.nome = novo.nome;
	config_.sobre.texto = novo.texto;
	config_.sobre.contorno = novo.contorno;
	config_.sobre.fundo = novo.fundo;
	config_.sobre.sumir = novo.sumir;
	config_.letraPainel = painel->value();
	aplicarLetra();
	if (!salvarChat(config_))
		QMessageBox::warning(this, T("Chat.Titulo"), T("Erro.Salvar"));
	if (mudouT)
		twitch_.ligar(t);
	if (mudouK)
		kick_.ligar(k);
	aplicarSobre();
	atualizarEstado();
}
