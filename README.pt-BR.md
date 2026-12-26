<picture>
  <source media="(prefers-color-scheme: dark)" srcset="marca/svg/squelch-panel_logo-fundo-escuro.svg">
  <img src="marca/svg/squelch-panel_logo-fundo-claro.svg" alt="Squelch Panel" width="420">
</picture>

**Lives, chat e informações num painel só, dentro do OBS.**

[English](README.md)

O Squelch Panel é um plugin gratuito e de código aberto para o OBS Studio no Windows, feito para quem transmite sem equipe, com um monitor só, para mais de uma plataforma. Ele acrescenta três painéis com a mesma cara do OBS.

> **Beta.** Tem testes automáticos e funciona no PC de quem criou, mas ainda não passou por uma live longa. Experimente antes numa live privada.

## O que faz

**Multistream**
- Envia a mesma transmissão para outros destinos (Kick, YouTube ou qualquer servidor RTMP/RTMPS) sem codificar duas vezes.
- Cada destino tem sua faixa de som: dá para deixar a música fora do YouTube, por exemplo.
- Cada destino pode iniciar junto com o OBS ou à mão.

**Chat**
- Mensagens da Twitch, da Kick e do YouTube numa lista só, com o ícone da plataforma em cada uma.
- Chat transparente por cima do jogo, que ignora o mouse, some aos poucos e não aparece na transmissão. Fonte, tamanho, espessura, contorno e fundo ficam por sua conta.

**Informações da live**
- Troca título e categoria na Twitch, na Kick e no YouTube de uma vez.
- Busca de jogos com a capa e quanta gente está assistindo na Twitch e na Kick, e confere se o jogo existe nas duas antes de aplicar.
- No YouTube, também descrição, privacidade e thumbnail. Se não houver live, ele cria.

## Instalar

Você precisa do Windows 10 ou 11 (64 bits) e do OBS Studio 33. Foi testado no 33.0.3.

1. Baixe `squelch-panel-<versão>-windows-x64.zip` na [página Releases](https://github.com/Tushirotv/squelch-panel/releases).
2. Feche o OBS.
3. Extraia o zip em `C:\ProgramData\obs-studio\plugins`. Se a pasta não existir, crie. O resultado é `C:\ProgramData\obs-studio\plugins\squelch-panel\squelch-panel.dll`.
4. Abra o OBS e ligue os painéis no menu **Painéis**: **Multistream**, **Chat** e **Informações da live**.

Para desinstalar, feche o OBS e apague a pasta `squelch-panel`.

## Configurar

**Outros destinos.** No painel Multistream, coloque o servidor e a chave de transmissão de cada plataforma. O destino principal continua sendo o das configurações do OBS. Use um codificador H.264 e desligue a transmissão aprimorada da Twitch.

**Chat da Twitch e da Kick.** Escreva o nome dos canais. Não precisa de login.

**Título, categoria e chat do YouTube.** Precisam de autorização, na janela **Contas** (a engrenagem do painel Informações da live). Na Twitch, clique em autorizar e confirme no site. Na Kick e no YouTube, por enquanto, você usa um app seu: a janela mostra os passos e abre a página certa.

## Privacidade

- Não existe servidor do Squelch Panel nem coleta de uso. O plugin fala direto com as plataformas.
- Chaves, segredos e autorizações são cifrados pelo Windows (DPAPI) e só abrem com o seu usuário, no seu PC.
- Ao autorizar Kick e Google, o plugin escuta na porta 48150, só dentro do seu PC, e fecha em seguida.

## Limites conhecidos

- Só Windows.
- A Kick não oferece leitura pública oficial do chat para este uso. O plugin lê como o site lê, então pode parar se a Kick mudar algo.
- O YouTube tem uma cota diária. Quando ela acaba, o chat do YouTube para até o dia seguinte.

## Compilar

Você precisa do Visual Studio 2022 (ou Build Tools) com C++ e do OBS Studio instalado na pasta padrão.

```powershell
.\preparar.ps1     # baixa o código do OBS, obs-deps e Qt (cerca de 330 MB)
.\compilar.ps1     # compila o plugin
.\testes\rodar.ps1 "$env:TEMP\squelch-panel-testes"   # testes, precisa do Python
.\instalar.ps1     # copia para o OBS, com ele fechado
.\empacotar.ps1    # cria o zip para distribuir, em dist
```

## Licença

[GPL-2.0-or-later](LICENSE). A letra Inter Tight, usada na logo, tem a [SIL Open Font License](marca/fonte/InterTight-OFL.txt).

O Squelch Panel é um projeto independente, sem ligação com OBS, Twitch, Kick, YouTube ou Google. Os nomes e logos são dos seus donos.
