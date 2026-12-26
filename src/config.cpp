#include "config.hpp"
#include <obs-frontend-api.h>
#include <util/bmem.h>
#include <windows.h>
#include <dpapi.h>

// A chave fica cifrada pelo Windows (DPAPI): so abre neste usuario, neste computador.
static QByteArray cifrar(const QString &texto)
{
	QByteArray claro = texto.toUtf8();
	DATA_BLOB in{DWORD(claro.size()), reinterpret_cast<BYTE *>(claro.data())}, out{};
	if (claro.isEmpty() || !CryptProtectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
		return {};
	QByteArray r = QByteArray(reinterpret_cast<char *>(out.pbData), int(out.cbData)).toBase64();
	LocalFree(out.pbData);
	return r;
}

static QString decifrar(const char *base64)
{
	QByteArray cifra = QByteArray::fromBase64(base64);
	DATA_BLOB in{DWORD(cifra.size()), reinterpret_cast<BYTE *>(cifra.data())}, out{};
	if (cifra.isEmpty() || !CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
		return {};
	QString r = QString::fromUtf8(reinterpret_cast<char *>(out.pbData), int(out.cbData));
	SecureZeroMemory(out.pbData, out.cbData);
	LocalFree(out.pbData);
	return r;
}

static QByteArray caminho(const char *arquivo = "squelch-panel.json")
{
	char *pasta = obs_frontend_get_current_profile_path();
	QByteArray r = pasta ? QByteArray(pasta) + "/" + arquivo : QByteArray();
	bfree(pasta);
	return r;
}

QList<ConfigDestino> lerDestinos()
{
	QList<ConfigDestino> lista;
	const QByteArray arquivo = caminho();
	obs_data_t *dados = arquivo.isEmpty() ? nullptr : obs_data_create_from_json_file(arquivo.constData());
	if (!dados) {
		// Primeira vez: destinos prontos, faltando a chave. YouTube na faixa 2, sem musica.
		lista.append({"Kick", "", "", 1, false});
		lista.append({"YouTube", "rtmps://a.rtmps.youtube.com:443/live2", "", 2, false});
		return lista;
	}
	obs_data_array_t *itens = obs_data_get_array(dados, "destinos");
	for (size_t i = 0; i < obs_data_array_count(itens); i++) {
		obs_data_t *d = obs_data_array_item(itens, i);
		ConfigDestino c;
		c.nome = QString::fromUtf8(obs_data_get_string(d, "nome"));
		c.servidor = QString::fromUtf8(obs_data_get_string(d, "servidor"));
		c.chave = decifrar(obs_data_get_string(d, "chave_cifrada"));
		c.faixa = qBound(1, int(obs_data_get_int(d, "faixa")), 6);
		c.junto = obs_data_get_bool(d, "junto");
		lista.append(c);
		obs_data_release(d);
	}
	obs_data_array_release(itens);
	obs_data_release(dados);
	return lista;
}

bool salvarDestinos(const QList<ConfigDestino> &lista)
{
	const QByteArray arquivo = caminho();
	if (arquivo.isEmpty())
		return false;
	obs_data_t *dados = obs_data_create();
	obs_data_array_t *itens = obs_data_array_create();
	for (const ConfigDestino &c : lista) {
		obs_data_t *d = obs_data_create();
		obs_data_set_string(d, "nome", c.nome.toUtf8().constData());
		obs_data_set_string(d, "servidor", c.servidor.toUtf8().constData());
		obs_data_set_string(d, "chave_cifrada", cifrar(c.chave).constData());
		obs_data_set_int(d, "faixa", c.faixa);
		obs_data_set_bool(d, "junto", c.junto);
		obs_data_array_push_back(itens, d);
		obs_data_release(d);
	}
	obs_data_set_array(dados, "destinos", itens);
	const bool ok = obs_data_save_json_safe(dados, arquivo.constData(), "tmp", nullptr);
	obs_data_array_release(itens);
	obs_data_release(dados);
	if (!ok)
		blog(LOG_ERROR, "[squelch-panel] nao foi possivel salvar os destinos");
	return ok;
}

ConfigChat lerChat()
{
	ConfigChat c;
	const QByteArray arquivo = caminho("squelch-panel-chat.json");
	obs_data_t *d = arquivo.isEmpty() ? nullptr : obs_data_create_from_json_file(arquivo.constData());
	if (!d)
		return c;
	c.twitch = QString::fromUtf8(obs_data_get_string(d, "twitch"));
	c.kick = QString::fromUtf8(obs_data_get_string(d, "kick"));
	const ConfigSobre p;
	obs_data_set_default_int(d, "x", p.area.x());
	obs_data_set_default_int(d, "y", p.area.y());
	obs_data_set_default_int(d, "largura", p.area.width());
	obs_data_set_default_int(d, "altura", p.area.height());
	auto lerEstilo = [d](const QByteArray &nome, EstiloTexto &e) {
		const QByteArray f = nome + "_fonte", t = nome + "_tamanho", w = nome + "_peso";
		obs_data_set_default_string(d, f.constData(), e.fonte.toUtf8().constData());
		obs_data_set_default_int(d, t.constData(), e.tamanho);
		obs_data_set_default_int(d, w.constData(), e.peso);
		e.fonte = QString::fromUtf8(obs_data_get_string(d, f.constData()));
		e.tamanho = qBound(8, int(obs_data_get_int(d, t.constData())), 96);
		e.peso = qBound(100, int(obs_data_get_int(d, w.constData())), 900);
	};
	lerEstilo("nome", c.sobre.nome);
	lerEstilo("texto", c.sobre.texto);
	obs_data_set_default_int(d, "contorno", p.contorno);
	obs_data_set_default_int(d, "fundo", p.fundo);
	obs_data_set_default_int(d, "sumir", p.sumir);
	auto n = [d](const char *chave) { return int(obs_data_get_int(d, chave)); };
	c.sobre.ligado = obs_data_get_bool(d, "sobrepor");
	c.sobre.area = QRect(n("x"), n("y"), n("largura"), n("altura"));
	c.sobre.contorno = qBound(0, n("contorno"), 6);
	c.letraPainel = n("letra_painel") > 0 ? qBound(8, n("letra_painel"), 48) : 0;
	c.sobre.fundo = qBound(0, n("fundo"), 100);
	c.sobre.sumir = qBound(0, n("sumir"), 600);
	obs_data_release(d);
	return c;
}

bool salvarChat(const ConfigChat &c)
{
	const QByteArray arquivo = caminho("squelch-panel-chat.json");
	if (arquivo.isEmpty())
		return false;
	obs_data_t *d = obs_data_create();
	obs_data_set_string(d, "twitch", c.twitch.toUtf8().constData());
	obs_data_set_string(d, "kick", c.kick.toUtf8().constData());
	obs_data_set_bool(d, "sobrepor", c.sobre.ligado);
	obs_data_set_int(d, "x", c.sobre.area.x());
	obs_data_set_int(d, "y", c.sobre.area.y());
	obs_data_set_int(d, "largura", c.sobre.area.width());
	obs_data_set_int(d, "altura", c.sobre.area.height());
	auto gravarEstilo = [d](const QByteArray &nome, const EstiloTexto &e) {
		obs_data_set_string(d, (nome + "_fonte").constData(), e.fonte.toUtf8().constData());
		obs_data_set_int(d, (nome + "_tamanho").constData(), e.tamanho);
		obs_data_set_int(d, (nome + "_peso").constData(), e.peso);
	};
	gravarEstilo("nome", c.sobre.nome);
	gravarEstilo("texto", c.sobre.texto);
	obs_data_set_int(d, "contorno", c.sobre.contorno);
	obs_data_set_int(d, "letra_painel", c.letraPainel);
	obs_data_set_int(d, "fundo", c.sobre.fundo);
	obs_data_set_int(d, "sumir", c.sobre.sumir);
	const bool ok = obs_data_save_json_safe(d, arquivo.constData(), "tmp", nullptr);
	obs_data_release(d);
	if (!ok)
		blog(LOG_ERROR, "[squelch-panel] nao foi possivel salvar o chat");
	return ok;
}

static const char *const PLATAFORMAS[3] = {"twitch", "kick", "youtube"};

QList<ConfigConta> lerContas()
{
	QList<ConfigConta> lista(3);
	const QByteArray arquivo = caminho("squelch-panel-contas.json");
	obs_data_t *dados = arquivo.isEmpty() ? nullptr : obs_data_create_from_json_file(arquivo.constData());
	if (!dados)
		return lista;
	for (int i = 0; i < 3; i++) {
		obs_data_t *d = obs_data_get_obj(dados, PLATAFORMAS[i]);
		if (!d)
			continue;
		lista[i] = {QString::fromUtf8(obs_data_get_string(d, "app")), decifrar(obs_data_get_string(d, "segredo_cifrado")),
			    decifrar(obs_data_get_string(d, "renovar_cifrado")), QString::fromUtf8(obs_data_get_string(d, "nome")),
			    QString::fromUtf8(obs_data_get_string(d, "id"))};
		obs_data_release(d);
	}
	obs_data_release(dados);
	return lista;
}

bool salvarContas(const QList<ConfigConta> &lista)
{
	const QByteArray arquivo = caminho("squelch-panel-contas.json");
	if (arquivo.isEmpty() || lista.size() != 3)
		return false;
	obs_data_t *dados = obs_data_create();
	for (int i = 0; i < 3; i++) {
		obs_data_t *d = obs_data_create();
		obs_data_set_string(d, "app", lista[i].app.toUtf8().constData());
		obs_data_set_string(d, "segredo_cifrado", cifrar(lista[i].segredo).constData());
		obs_data_set_string(d, "renovar_cifrado", cifrar(lista[i].renovar).constData());
		obs_data_set_string(d, "nome", lista[i].nome.toUtf8().constData());
		obs_data_set_string(d, "id", lista[i].id.toUtf8().constData());
		obs_data_set_obj(dados, PLATAFORMAS[i], d);
		obs_data_release(d);
	}
	const bool ok = obs_data_save_json_safe(dados, arquivo.constData(), "tmp", nullptr);
	obs_data_release(dados);
	if (!ok)
		blog(LOG_ERROR, "[squelch-panel] nao foi possivel salvar as contas");
	return ok;
}

QString ConfigInfo::naKick(const QString &jogo) const
{
	for (const auto &j : jogosKick)
		if (j.first.compare(jogo, Qt::CaseInsensitive) == 0)
			return j.second;
	return jogo;
}

void ConfigInfo::lembrarNaKick(const QString &jogo, const QString &nome)
{
	jogosKick.removeIf([&](const auto &j) { return j.first.compare(jogo, Qt::CaseInsensitive) == 0; });
	if (jogo.isEmpty() || nome.isEmpty())
		return;
	jogosKick.append({jogo, nome});
	while (jogosKick.size() > 100)
		jogosKick.removeFirst();
}

ConfigInfo lerInfo()
{
	ConfigInfo c;
	const QByteArray arquivo = caminho("squelch-panel-info.json");
	obs_data_t *d = arquivo.isEmpty() ? nullptr : obs_data_create_from_json_file(arquivo.constData());
	if (!d)
		return c;
	auto texto = [d](const char *chave) { return QString::fromUtf8(obs_data_get_string(d, chave)); };
	c.titulo = texto("titulo");
	c.categoria = texto("categoria");
	c.descricao = texto("descricao");
	c.privacidade = texto("privacidade");
	c.capa = texto("capa");
	c.categoriaYouTube = texto("categoria_youtube");
	for (int i = 0; i < 3; i++) {
		obs_data_set_default_bool(d, PLATAFORMAS[i], true);
		c.marcadas[i] = obs_data_get_bool(d, PLATAFORMAS[i]);
	}
	obs_data_array_t *jogos = obs_data_get_array(d, "jogos_kick");
	for (size_t i = 0; i < obs_data_array_count(jogos); i++) {
		obs_data_t *j = obs_data_array_item(jogos, i);
		c.lembrarNaKick(QString::fromUtf8(obs_data_get_string(j, "jogo")), QString::fromUtf8(obs_data_get_string(j, "kick")));
		obs_data_release(j);
	}
	obs_data_array_release(jogos);
	obs_data_release(d);
	return c;
}

bool salvarInfo(const ConfigInfo &c)
{
	const QByteArray arquivo = caminho("squelch-panel-info.json");
	if (arquivo.isEmpty())
		return false;
	obs_data_t *d = obs_data_create();
	obs_data_set_string(d, "titulo", c.titulo.toUtf8().constData());
	obs_data_set_string(d, "categoria", c.categoria.toUtf8().constData());
	obs_data_set_string(d, "descricao", c.descricao.toUtf8().constData());
	obs_data_set_string(d, "privacidade", c.privacidade.toUtf8().constData());
	obs_data_set_string(d, "capa", c.capa.toUtf8().constData());
	obs_data_set_string(d, "categoria_youtube", c.categoriaYouTube.toUtf8().constData());
	for (int i = 0; i < 3; i++)
		obs_data_set_bool(d, PLATAFORMAS[i], c.marcadas[i]);
	obs_data_array_t *jogos = obs_data_array_create();
	for (const auto &par : c.jogosKick) {
		obs_data_t *j = obs_data_create();
		obs_data_set_string(j, "jogo", par.first.toUtf8().constData());
		obs_data_set_string(j, "kick", par.second.toUtf8().constData());
		obs_data_array_push_back(jogos, j);
		obs_data_release(j);
	}
	obs_data_set_array(d, "jogos_kick", jogos);
	obs_data_array_release(jogos);
	const bool ok = obs_data_save_json_safe(d, arquivo.constData(), "tmp", nullptr);
	obs_data_release(d);
	return ok;
}