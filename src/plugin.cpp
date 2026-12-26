// Squelch Panel: plugin do OBS para multistream, informacoes da live e chat.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <obs-module.h>
#include <obs-frontend-api.h>
#include "painel.hpp"
#include "painelchat.hpp"
#include "painelinfo.hpp"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("squelch-panel", "en-US")

static Contas *contas = nullptr; // das duas: informacoes da live e chat
static constexpr const char *ID_PAINEL = "squelch-panel-multistream";

bool obs_module_load(void)
{
	// O OBS passa a ser dono do painel e o destroi ao fechar
	auto *painel = new Painel();
	if (!obs_frontend_add_dock_by_id(ID_PAINEL, obs_module_text("Painel.Titulo"), painel)) {
		delete painel;
		blog(LOG_ERROR, "[squelch-panel] nao foi possivel criar o painel");
		return false;
	}
	contas = new Contas();
	auto *info = new PainelInfo(contas);
	if (!obs_frontend_add_dock_by_id("squelch-panel-info", obs_module_text("Info.Titulo"), info)) {
		delete info;
		blog(LOG_ERROR, "[squelch-panel] nao foi possivel criar o painel de informacoes");
	}
	auto *chat = new PainelChat(contas);
	if (!obs_frontend_add_dock_by_id("squelch-panel-chat", obs_module_text("Chat.Titulo"), chat)) {
		delete chat;
		blog(LOG_ERROR, "[squelch-panel] nao foi possivel criar o painel de chat");
	}
	blog(LOG_INFO, "[squelch-panel] versao %s carregada", PLUGIN_VERSAO);
	return true;
}

void obs_module_unload(void)
{
	delete contas;
	contas = nullptr;
	blog(LOG_INFO, "[squelch-panel] descarregada");
}