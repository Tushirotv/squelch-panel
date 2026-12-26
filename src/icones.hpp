#pragma once
#include <QIcon>

// Icones de linha no estilo do OBS, na cor do texto do tema em uso
enum class Icone { Adicionar, Remover, Configurar, Transmitir, Parar, LimparChat, SobreJogo, Mouse };
QIcon desenharBotao(Icone qual, const QColor &cor);
