#pragma once
#include <QByteArray>
#include <QObject>
#include <QUrl>
#include <memory>

struct Nucleo;

struct Pedido {
	QByteArray metodo = "GET";
	QUrl url;
	QByteArray cabecalhos; // "Nome: valor", separados por \r\n
	QByteArray corpo;
	bool aosPoucos = false; // resposta 200 chega em pedacos, enquanto o servidor ainda escreve
};

// Uma conexao por vez, segura (TLS do Windows) e assincrona: pedido HTTP ou WebSocket.
// Os sinais chegam sempre na thread da interface.
class Conexao : public QObject {
	Q_OBJECT

public:
	explicit Conexao(QObject *pai = nullptr);
	~Conexao() override;

	void pedir(const QUrl &url, const QByteArray &json = QByteArray()); // sem json: GET; com json: POST
	void pedir(const Pedido &p);
	void abrirSocket(const QUrl &url);
	void enviar(const QByteArray &texto);
	void fechar(); // sem sinais depois disso

	static void encerrarTudo(); // ao fechar o OBS, com todas as conexoes ja fechadas

signals:
	void respondeu(int codigo, QByteArray corpo);
	void pedaco(QByteArray parte); // so com aosPoucos; respondeu() vem no fim, sem corpo
	void aberta();
	void texto(QByteArray mensagem);
	void caiu(QString motivo);

private:
	void comecar(const Pedido &p, bool socket);
	std::shared_ptr<Nucleo> nucleo_;
};
