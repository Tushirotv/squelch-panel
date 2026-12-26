#include "destino.hpp"
#include <QUrl>
#include <obs-module.h>
#include <util/platform.h>
#include <cstring>

// Os servidores da Kick aparecem no site sem o "/app" que o protocolo exige
static QString ajustarServidor(const QString &texto)
{
	QString s = texto.trimmed();
	const QUrl url(s);
	if (url.host().endsWith("live-video.net") && (url.path().isEmpty() || url.path() == "/")) {
		while (s.endsWith('/'))
			s.chop(1);
		s += "/app";
	}
	return s;
}

Destino::Destino(ConfigDestino c, QObject *pai) : QObject(pai), config(std::move(c)) {}

Destino::~Destino()
{
	soltar();
}

bool Destino::ativo() const
{
	return estado_ != Estado::Parado && estado_ != Estado::Erro;
}

void Destino::mudar(Estado novo, const QString &erro)
{
	estado_ = novo;
	erro_ = erro;
	if (novo != Estado::NoAr)
		kbps_ = 0;
	emit mudou();
}

bool Destino::falhar(const char *texto)
{
	blog(LOG_WARNING, "[squelch-panel] '%s' nao iniciou: %s", config.nome.toUtf8().constData(), texto);
	soltar();
	mudar(Estado::Erro, texto);
	return false;
}

void Destino::ligarSinais(bool ligar)
{
	signal_handler_t *sh = obs_output_get_signal_handler(saida_);
	auto f = ligar ? signal_handler_connect : signal_handler_disconnect;
	f(sh, "start", aoIniciar, this);
	f(sh, "stop", aoParar, this);
	f(sh, "reconnect", aoReconectar, this);
	f(sh, "reconnect_success", aoVoltar, this);
}

bool Destino::iniciar(obs_output_t *principal)
{
	if (ativo())
		return true;
	soltar();

	if (config.chave.isEmpty() || config.servidor.isEmpty())
		return falhar("Erro.SemChave");
	obs_encoder_t *video = principal ? obs_output_get_video_encoder(principal) : nullptr;
	if (!video || !obs_encoder_active(video))
		return falhar("Erro.SemTransmissao");
	if (obs_output_get_video_encoder2(principal, 1))
		return falhar("Erro.VariasQualidades");
	const char *codec = obs_encoder_get_codec(video);
	if (!codec || strcmp(codec, "h264") != 0)
		return falhar("Erro.Codec");

	// Referencia propria: o video continua mesmo que a transmissao do OBS caia
	video_ = obs_encoder_get_ref(video);

	const QByteArray nome = ("Squelch Panel " + config.nome).toUtf8();
	obs_data_t *ajustes = obs_data_create();
	obs_data_set_string(ajustes, "server", ajustarServidor(config.servidor).toUtf8().constData());
	obs_data_set_string(ajustes, "key", config.chave.toUtf8().constData());
	servico_ = obs_service_create_private("rtmp_custom", nome.constData(), ajustes);
	obs_data_release(ajustes);

	ajustes = obs_data_create();
	obs_data_set_int(ajustes, "bitrate", 160);
	som_ = obs_audio_encoder_create("ffmpeg_aac", nome.constData(), ajustes, size_t(config.faixa - 1), nullptr);
	obs_data_release(ajustes);

	saida_ = obs_output_create("rtmp_output", nome.constData(), nullptr, nullptr);
	if (!servico_ || !som_ || !saida_)
		return falhar("Erro.Criar");

	obs_encoder_set_audio(som_, obs_get_audio());
	obs_output_set_video_encoder(saida_, video_);
	obs_output_set_audio_encoder(saida_, som_, 0);
	obs_output_set_service(saida_, servico_);
	obs_output_set_reconnect_settings(saida_, 25, 2);
	obs_output_set_delay(saida_, obs_output_get_delay(principal), OBS_OUTPUT_DELAY_PRESERVE);
	ligarSinais(true);

	amostras_.clear();
	mudar(Estado::Conectando);
	if (!obs_output_start(saida_))
		return falhar("Erro.Conectar");
	blog(LOG_INFO, "[squelch-panel] '%s' conectando, faixa de som %d", config.nome.toUtf8().constData(),
	     config.faixa);
	return true;
}

void Destino::parar()
{
	if (!saida_ || !ativo() || estado_ == Estado::Parando)
		return;
	mudar(Estado::Parando);
	obs_output_stop(saida_);
}

void Destino::soltar()
{
	if (saida_) {
		ligarSinais(false);
		if (obs_output_active(saida_) || obs_output_reconnecting(saida_))
			obs_output_force_stop(saida_);
		obs_output_release(saida_);
		saida_ = nullptr;
	}
	if (som_) {
		obs_encoder_release(som_);
		som_ = nullptr;
	}
	if (video_) {
		obs_encoder_release(video_);
		video_ = nullptr;
	}
	if (servico_) {
		obs_service_release(servico_);
		servico_ = nullptr;
	}
	estado_ = Estado::Parado;
	kbps_ = 0;
}

void Destino::medir()
{
	if (estado_ != Estado::NoAr || !saida_)
		return;
	const uint64_t bytes = obs_output_get_total_bytes(saida_), agora = os_gettime_ns();
	// Media de 4 s: cobre dois ciclos de quadro-chave, senao o numero pula
	if (!amostras_.isEmpty() && bytes < amostras_.last().first)
		amostras_.clear();
	amostras_.append({bytes, agora});
	if (amostras_.size() > 5)
		amostras_.removeFirst();
	if (amostras_.size() > 1)
		kbps_ = int(double(bytes - amostras_.first().first) * 8.0 * 1e6 / double(agora - amostras_.first().second));
}

double Destino::perda() const
{
	const int total = saida_ ? obs_output_get_total_frames(saida_) : 0;
	return total > 0 ? 100.0 * obs_output_get_frames_dropped(saida_) / total : 0.0;
}

// Os avisos do OBS chegam de outras threads; tudo segue para a thread da interface.

void Destino::aoIniciar(void *dado, calldata_t *)
{
	auto *d = static_cast<Destino *>(dado);
	QMetaObject::invokeMethod(d, [d] {
		if (d->estado_ == Estado::Conectando) {
			blog(LOG_INFO, "[squelch-panel] '%s' no ar", d->config.nome.toUtf8().constData());
			d->mudar(Estado::NoAr);
		}
	}, Qt::QueuedConnection);
}

void Destino::aoReconectar(void *dado, calldata_t *)
{
	auto *d = static_cast<Destino *>(dado);
	QMetaObject::invokeMethod(d, [d] {
		if (d->ativo() && d->estado_ != Estado::Parando)
			d->mudar(Estado::Reconectando);
	}, Qt::QueuedConnection);
}

void Destino::aoVoltar(void *dado, calldata_t *)
{
	auto *d = static_cast<Destino *>(dado);
	QMetaObject::invokeMethod(d, [d] {
		if (d->estado_ == Estado::Reconectando) {
			d->amostras_.clear();
			d->mudar(Estado::NoAr);
		}
	}, Qt::QueuedConnection);
}

void Destino::aoParar(void *dado, calldata_t *cd)
{
	auto *d = static_cast<Destino *>(dado);
	const int codigo = int(calldata_int(cd, "code"));
	QMetaObject::invokeMethod(d, [d, codigo] {
		if (!d->ativo())
			return;
		blog(LOG_INFO, "[squelch-panel] '%s' parou, codigo %d", d->config.nome.toUtf8().constData(), codigo);
		const char *texto = nullptr;
		if (codigo == OBS_OUTPUT_CONNECT_FAILED || codigo == OBS_OUTPUT_BAD_PATH)
			texto = "Erro.Conectar";
		else if (codigo == OBS_OUTPUT_INVALID_STREAM)
			texto = "Erro.ChaveRecusada";
		else if (codigo == OBS_OUTPUT_DISCONNECTED)
			texto = "Erro.Caiu";
		else if (codigo != OBS_OUTPUT_SUCCESS)
			texto = "Erro.Outro";
		d->soltar();
		if (texto)
			d->mudar(Estado::Erro, texto);
		else
			d->mudar(Estado::Parado);
	}, Qt::QueuedConnection);
}
