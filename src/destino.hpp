#pragma once
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <obs.h>

struct ConfigDestino {
	QString nome;
	QString servidor;
	QString chave;
	int faixa = 1;      // faixa de som do OBS, 1 a 6
	bool junto = false; // inicia e para com a transmissao do OBS
};

// Uma transmissao extra. Usa o mesmo video ja codificado pelo OBS e codifica so o som da faixa escolhida.
class Destino : public QObject {
	Q_OBJECT

public:
	enum class Estado { Parado, Conectando, NoAr, Reconectando, Parando, Erro };

	explicit Destino(ConfigDestino config, QObject *pai = nullptr);
	~Destino() override;

	ConfigDestino config;

	bool iniciar(obs_output_t *principal);
	void parar();
	void soltar(); // para na hora e libera tudo

	Estado estado() const { return estado_; }
	bool ativo() const;
	QString erro() const { return erro_; } // chave do texto de erro
	void medir(); // chamar uma vez por segundo
	int kbps() const { return kbps_; }
	double perda() const;

signals:
	void mudou();

private:
	static void aoIniciar(void *dado, calldata_t *cd);
	static void aoParar(void *dado, calldata_t *cd);
	static void aoReconectar(void *dado, calldata_t *cd);
	static void aoVoltar(void *dado, calldata_t *cd);
	void ligarSinais(bool ligar);
	void mudar(Estado novo, const QString &erro = QString());
	bool falhar(const char *texto);

	obs_output_t *saida_ = nullptr;
	obs_service_t *servico_ = nullptr;
	obs_encoder_t *video_ = nullptr;
	obs_encoder_t *som_ = nullptr;
	Estado estado_ = Estado::Parado;
	QString erro_;
	QList<QPair<uint64_t, uint64_t>> amostras_; // bytes enviados, instante
	int kbps_ = 0;
};
