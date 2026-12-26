# BloodRec para Windows

**[Baixar BloodRec.exe para Windows x64](https://github.com/LuizAugustoFH-77/BloodRec/releases/latest/download/BloodRec.exe)** · [Versões e somas SHA-256](https://github.com/LuizAugustoFH-77/BloodRec/releases/latest) · [English](../README.md)

O BloodRec grava a tela inteira ou uma janela em MP4. Você pode incluir o som do sistema, o microfone e o cursor. Basta abrir o executável. Para gravar, o computador precisa de uma GPU com Direct3D 11 e de um codificador compatível com AMD AMF ou H.264 pelo Media Foundation.

![Janela principal do BloodRec em português](bloodrec.png)

Para controlar o cursor e ocultar o gravador na captura, recomendamos o Windows x64 a partir da compilação 19041. Uma borda do sistema pode aparecer ao gravar uma janela. Se o Windows informar que falta `VCRUNTIME140.dll`, instale o [Microsoft Visual C++ Redistributable x64](https://aka.ms/vc14/vc_redist.x64.exe).

## Primeira gravação

1. Em **Captura**, escolha **Tela** ou **Janela** e selecione a fonte na lista. Abra **Prévia** para conferir o enquadramento.
2. Ative **Sistema** e **Microfone** conforme necessário. O nome do dispositivo aparece quando o canal está ligado.
3. Em **Vídeo**, escolha resolução, quadros por segundo, qualidade e codec. Para começar, experimente 1080p, 60 FPS e o perfil **Econômico**. Se o reprodutor não abrir HEVC, experimente H.264 na próxima gravação.
4. Clique no lápis para escolher a pasta. Clique em **Gravar** ou pressione **F9**. Use **F9** novamente para salvar e clique na pasta para ver os arquivos.

Durante a gravação, a prévia fica pausada. O cronômetro continua indicando o tempo gravado. Ao fechar a janela, o aplicativo fica na bandeja por padrão. Para encerrá-lo, clique com o botão direito no ícone de gota e escolha **Sair**.

## Atalhos

| Tecla | Ação |
|---|---|
| F9 | Iniciar ou parar a gravação, ou cancelar a contagem |
| F10 | Pausar ou retomar |
| F12 | Salvar uma captura PNG do monitor selecionado |
| F11 ou Alt+Enter | Alternar a tela cheia do aplicativo |
| Esc | Fechar um menu, cancelar a contagem, voltar dos ajustes ou sair da tela cheia |

F9, F10 e F12 são atalhos globais. Se outro programa já estiver usando uma dessas teclas, use os controles da janela ou da bandeja.

## Ajustes e arquivos

Em **Ajustes**, você pode ativar a contagem de três segundos e o indicador na tela, ocultar o BloodRec na captura e mudar o comportamento ao fechar. A seção **Formato** reúne controle de taxa do vídeo, taxa do áudio e ganhos de volume. Com H.264, a opção **fMP4** solicita MP4 fragmentado quando disponível.

| Arquivo | Local padrão |
|---|---|
| Vídeos e capturas | `%USERPROFILE%\Videos\BloodRec` |
| Preferências | `%APPDATA%\BloodRec\config.json` |
| Registro da última sessão | `%APPDATA%\BloodRec\logs\last_session.log` |

Se você usava o FluxRec, o BloodRec procura as preferências antigas quando não encontra a nova configuração. Isso preserva a pasta de saída que você escolheu. Os novos ajustes ficam em BloodRec e os arquivos antigos permanecem onde estavam.

## Compactar um vídeo

O botão **AV1** permite escolher um vídeo para compactar depois da gravação. Esse recurso opcional usa `ffmpeg` com `libsvtav1` e `ffprobe` disponíveis no `PATH`. O original é preservado. Se já houver um arquivo com o mesmo nome terminado em `_av1.mp4`, ele será substituído.

## Linha de comando

No PowerShell, abra a pasta do executável. Para gravar dez segundos do monitor sem áudio e consultar o registro da sessão, use os dois primeiros comandos. O terceiro mostra as opções completas.

```powershell
.\BloodRec.exe --record-seconds 10 --source monitor --no-audio --out teste.mp4
.\BloodRec.exe --last-log
.\BloodRec.exe --help --lang pt
```

O limite de 0,5 a 600 segundos vale para `--record-seconds`. A interface gráfica permite gravações mais longas.

Para compilar ou contribuir, consulte as [instruções de compilação](../README.md#build), o [guia de contribuição](../CONTRIBUTING.md) e a [arquitetura](ARCHITECTURE.md).
