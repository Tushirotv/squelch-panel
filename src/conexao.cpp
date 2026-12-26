#include "conexao.hpp"
#include <QCoreApplication>
#include <QEvent>
#include <QList>
#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <windows.h>
#include <winhttp.h>

static constexpr int LIMITE = 2 * 1024 * 1024; // resposta ou mensagem maior que isso e descartada

static std::atomic<int> vivos{0};
static std::mutex travaSessao;
static HINTERNET sessao = nullptr;

struct Nucleo {
	std::recursive_mutex trava;
	Conexao *dono = nullptr; // nulo depois de fechar()
	HINTERNET con = nullptr, pedido = nullptr, ws = nullptr;
	bool socket = false, terminou = false, aosPoucos = false;
	int codigo = 0;
	QByteArray corpo, acumulado;
	QList<QByteArray> fila; // o primeiro e o que esta sendo enviado
	char buffer[16384];

	Nucleo() { vivos++; }
	~Nucleo() { vivos--; }

	template<typename F> void avisar(F f)
	{
		std::lock_guard<std::recursive_mutex> l(trava);
		if (dono)
			QMetaObject::invokeMethod(dono, [d = dono, f] { f(d); }, Qt::QueuedConnection);
	}

	void soltar()
	{
		std::lock_guard<std::recursive_mutex> l(trava);
		HINTERNET a = ws, b = pedido, c = con;
		ws = pedido = con = nullptr;
		if (a)
			WinHttpCloseHandle(a);
		if (b)
			WinHttpCloseHandle(b);
		if (c)
			WinHttpCloseHandle(c);
	}

	void falhar(const QString &motivo)
	{
		std::lock_guard<std::recursive_mutex> l(trava);
		if (terminou)
			return;
		terminou = true;
		avisar([motivo](Conexao *d) { emit d->caiu(motivo); });
		soltar();
	}

	void receber()
	{
		std::lock_guard<std::recursive_mutex> l(trava);
		if (ws && WinHttpWebSocketReceive(ws, buffer, sizeof(buffer), nullptr, nullptr) != NO_ERROR)
			falhar("receber");
	}

	void enviarProximo()
	{
		std::lock_guard<std::recursive_mutex> l(trava);
		if (!ws || fila.isEmpty())
			return;
		QByteArray &m = fila.first();
		if (WinHttpWebSocketSend(ws, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, m.data(), DWORD(m.size())) != NO_ERROR)
			falhar("enviar");
	}
};

using Posse = std::shared_ptr<Nucleo>;

// Cada handle guarda sua propria posse do nucleo, solta so no ultimo aviso (HANDLE_CLOSING)
static void CALLBACK aoAviso(HINTERNET h, DWORD_PTR contexto, DWORD aviso, LPVOID info, DWORD tamanho)
{
	if (!contexto)
		return;
	auto *posse = reinterpret_cast<Posse *>(contexto);
	if (aviso == WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING) {
		delete posse;
		return;
	}
	const Posse n = *posse;
	std::lock_guard<std::recursive_mutex> l(n->trava);
	if (n->terminou || (h != n->pedido && h != n->ws))
		return;

	switch (aviso) {
	case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
		if (!WinHttpReceiveResponse(h, nullptr))
			n->falhar("resposta");
		break;

	case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE: {
		DWORD codigo = 0, t = sizeof(codigo);
		WinHttpQueryHeaders(h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
				    &codigo, &t, WINHTTP_NO_HEADER_INDEX);
		n->codigo = int(codigo);
		if (!n->socket) {
			if (!WinHttpReadData(h, n->buffer, sizeof(n->buffer), nullptr))
				n->falhar("leitura");
			break;
		}
		if (codigo != 101) {
			n->falhar(QString("codigo %1").arg(codigo));
			break;
		}
		auto *outra = new Posse(n);
		n->ws = WinHttpWebSocketCompleteUpgrade(h, reinterpret_cast<DWORD_PTR>(outra));
		if (!n->ws) {
			delete outra;
			n->falhar("socket");
			break;
		}
		n->pedido = nullptr;
		WinHttpCloseHandle(h);
		n->avisar([](Conexao *d) { emit d->aberta(); });
		n->receber();
		break;
	}

	case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
		if (n->socket) {
			const auto *s = static_cast<WINHTTP_WEB_SOCKET_STATUS *>(info);
			if (s->eBufferType == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
				n->falhar("fechado pelo servidor");
				break;
			}
			n->acumulado.append(n->buffer, int(s->dwBytesTransferred));
			if (n->acumulado.size() > LIMITE) {
				n->falhar("mensagem grande demais");
				break;
			}
			if (s->eBufferType == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) {
				n->avisar([m = n->acumulado](Conexao *d) { emit d->texto(m); });
				n->acumulado.clear();
			} else if (s->eBufferType == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE) {
				n->acumulado.clear();
			}
			n->receber();
		} else if (tamanho > 0 && n->acumulado.size() < LIMITE) {
			if (n->aosPoucos && n->codigo == 200)
				n->avisar([m = QByteArray(n->buffer, int(tamanho))](Conexao *d) { emit d->pedaco(m); });
			else
				n->acumulado.append(n->buffer, int(tamanho));
			if (!WinHttpReadData(h, n->buffer, sizeof(n->buffer), nullptr))
				n->falhar("leitura");
		} else {
			n->terminou = true;
			n->avisar([c = n->codigo, m = n->acumulado](Conexao *d) { emit d->respondeu(c, m); });
			n->soltar();
		}
		break;

	case WINHTTP_CALLBACK_STATUS_WRITE_COMPLETE:
		if (n->socket && !n->fila.isEmpty()) {
			n->fila.removeFirst();
			n->enviarProximo();
		}
		break;

	case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR:
		n->falhar(QString("erro %1").arg(static_cast<WINHTTP_ASYNC_RESULT *>(info)->dwError));
		break;
	}
}

static HINTERNET abrirSessao()
{
	std::lock_guard<std::mutex> l(travaSessao);
	if (!sessao) {
		sessao = WinHttpOpen(L"squelch-panel", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
				     WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC);
		if (sessao) {
			WinHttpSetTimeouts(sessao, 8000, 8000, 10000, 10000);
			WinHttpSetStatusCallback(sessao, aoAviso, WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS | WINHTTP_CALLBACK_FLAG_HANDLES, 0);
		}
	}
	return sessao;
}

Conexao::Conexao(QObject *pai) : QObject(pai) {}

Conexao::~Conexao()
{
	fechar();
}

void Conexao::fechar()
{
	if (!nucleo_)
		return;
	{
		std::lock_guard<std::recursive_mutex> l(nucleo_->trava);
		nucleo_->dono = nullptr;
		nucleo_->terminou = true;
		nucleo_->soltar();
	}
	nucleo_.reset();
	// Avisos que ja estavam na fila sao de uma conexao antiga
	QCoreApplication::removePostedEvents(this, QEvent::MetaCall);
}

void Conexao::pedir(const QUrl &url, const QByteArray &json)
{
	Pedido p;
	p.url = url;
	p.cabecalhos = "Accept: application/json";
	if (!json.isEmpty()) {
		p.metodo = "POST";
		p.cabecalhos += "\r\nContent-Type: application/json";
		p.corpo = json;
	}
	comecar(p, false);
}

void Conexao::pedir(const Pedido &p)
{
	comecar(p, false);
}

void Conexao::abrirSocket(const QUrl &url)
{
	Pedido p;
	p.url = url;
	comecar(p, true);
}

void Conexao::comecar(const Pedido &p, bool socket)
{
	const QUrl &url = p.url;
	fechar();
	nucleo_ = std::make_shared<Nucleo>();
	const Posse n = nucleo_;
	std::lock_guard<std::recursive_mutex> l(n->trava);
	n->dono = this;
	n->socket = socket;
	n->aosPoucos = p.aosPoucos;
	n->corpo = p.corpo;

	const bool seguro = url.scheme() == "https" || url.scheme() == "wss";
	const std::wstring servidor = url.host().toStdWString();
	const std::wstring caminho = url.toString(QUrl::RemoveScheme | QUrl::RemoveAuthority | QUrl::FullyEncoded).toStdWString();
	HINTERNET s = abrirSessao();
	n->con = s ? WinHttpConnect(s, servidor.c_str(), INTERNET_PORT(url.port(seguro ? 443 : 80)), 0) : nullptr;
	const std::wstring metodo = QString::fromLatin1(p.metodo).toStdWString(), cabecalhos = QString::fromLatin1(p.cabecalhos).toStdWString();
	n->pedido = n->con ? WinHttpOpenRequest(n->con, metodo.c_str(), caminho.c_str(), nullptr,
						WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, seguro ? WINHTTP_FLAG_SECURE : 0)
			   : nullptr;
	if (!n->pedido) {
		n->falhar("abrir");
		return;
	}
	auto *posse = new Posse(n);
	DWORD_PTR contexto = reinterpret_cast<DWORD_PTR>(posse);
	if (!WinHttpSetOption(n->pedido, WINHTTP_OPTION_CONTEXT_VALUE, &contexto, sizeof(contexto))) {
		delete posse;
		n->falhar("contexto");
		return;
	}
	if (socket)
		WinHttpSetOption(n->pedido, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0);
	if (p.cabecalhos.contains("Authorization:")) {
		// Uma autorizacao nunca segue para outro endereco
		DWORD nunca = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
		WinHttpSetOption(n->pedido, WINHTTP_OPTION_REDIRECT_POLICY, &nunca, sizeof(nunca));
	}
	if (p.aosPoucos)
		WinHttpSetTimeouts(n->pedido, 8000, 8000, 10000, 45000);
	const DWORD tamanho = DWORD(n->corpo.size());
	if (!WinHttpSendRequest(n->pedido, cabecalhos.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : cabecalhos.c_str(), DWORD(-1),
				tamanho ? n->corpo.data() : nullptr, tamanho, tamanho, contexto))
		n->falhar("pedido");
}

void Conexao::enviar(const QByteArray &texto)
{
	if (!nucleo_ || texto.isEmpty())
		return;
	std::lock_guard<std::recursive_mutex> l(nucleo_->trava);
	if (!nucleo_->ws)
		return;
	nucleo_->fila.append(texto);
	if (nucleo_->fila.size() == 1)
		nucleo_->enviarProximo();
}

void Conexao::encerrarTudo()
{
	// O Windows ainda avisa o fechamento de cada conexao: espera isso antes de o plugin sair da memoria
	for (int i = 0; i < 200 && vivos > 0; i++)
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	std::lock_guard<std::mutex> l(travaSessao);
	if (sessao) {
		WinHttpSetStatusCallback(sessao, nullptr, WINHTTP_CALLBACK_FLAG_ALL_NOTIFICATIONS, 0);
		WinHttpCloseHandle(sessao);
		sessao = nullptr;
	}
}
