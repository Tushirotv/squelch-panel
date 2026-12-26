#pragma once
#include <functional>
#include <memory>
#include "contas.hpp"

// Resultado para mostrar no painel: chave de texto e, se houver, o que a plataforma respondeu
struct Resultado {
	bool ok = false;
	QString chave, detalhe;
};
using Fim = std::function<void(const Resultado &)>;

struct Categoria {
	QString id, nome;
};

Resultado explicar(int codigo, const QByteArray &corpo);
void procurarCategorias(Conta &c, const QString &texto, std::function<void(int codigo, const QList<Categoria> &)> fim); // Twitch ou Kick
// Procura o jogo pelo nome exato. Sem ele, devolve os parecidos para a pessoa escolher
void conferirCategoria(Conta &c, const QString &nome, std::function<void(int codigo, const QString &achada, const QList<Categoria> &parecidas)> fim);
void lerTwitch(Conta &c, std::function<void(const QString &titulo, const QString &categoria)> fim);

void aplicarTwitch(Conta &c, const ConfigInfo &i, Fim fim);
void aplicarKick(Conta &c, const ConfigInfo &i, Fim fim);
// chave: a chave de transmissao do YouTube, so comparada aqui para achar a live que ela vai por no ar.
// capa: marca da ultima imagem enviada, para nao gastar cota com a mesma
void aplicarYouTube(Conta &c, const ConfigInfo &i, const QString &chave, std::shared_ptr<QString> capa, Fim fim);
