# Queimei um RC522, troquei de placa e descobri por que nem toda tag 13,56 MHz aceita ser clonada

*O que aconteceu na bancada quando tentei clonar uma tag de portaria com Arduino e descobri na prática a diferença entre frequência, nível lógico de 3,3V e Bloco 0 travado de fábrica.*

---

Tudo começou com uma ideia simples: eu tinha um Arduino Uno, um módulo RFID-RC522 e queria clonar uma tag de acesso. Parecia projeto de uma noite só. Ligue os 7 fios, suba o código de exemplo e pronto.

Não foi bem assim. Na primeira tentativa, o Monitor Serial devolveu `Firmware Version: 0x0 = (unknown)`. Tentei trocar cabos, refiz soldas, rodei teste de SPI em bit-bang a 50 kHz e o chip continuava mudo.

O LED vermelho do módulo acendia normalmente, o que engana muita gente (inclusive me enganou por um bom tempo). Mas, revisando uma foto da montagem, achei o erro: o pino `3.3V` do RC522 tinha ido parar no `IOREF` do Arduino Uno, que entrega 5V, enquanto o chip MFRC522 suporta no máximo 4,0V na alimentação.

O LED continuava aceso porque fica ligado direto na entrada de energia com um resistor. O chip no meio da placa tinha ido embora.

## O teste que separa chip morto de fio trocado

Antes de sair culpando a biblioteca ou o Arduino, fiz dois testes simples para ter certeza do que estava vivo na bancada.

Primeiro, desconectei o RC522 e liguei um único jumper entre o pino `11` (`MOSI`) e o pino `12` (`MISO`) do Arduino Uno. Esse teste de loopback envia bytes (`0x55`, `0xAA`, `0x42`, `0x91`) e confere se o mesmo valor volta na hora. Voltou tudo certinho: o Arduino estava saudável.

Depois, com um RC522 novo em mãos, decidi não repetir o mesmo erro de arquitetura. Olhei para tudo o que eu tinha separado na mesa para escolher o circuito mais seguro.

![Bancada com os hardwares avaliados: Arduino Uno, FTDI, M5StickC PLUS2, diodos 1N4007, RC522 novo, tags e OPEN-SMART ONE SE](assets/hardware-tag.jpeg)

Na foto acima tinha Arduino Uno, M5StickC PLUS2, adaptador FTDI, diodos 1N4007 e uma placa **OPEN-SMART ONE SE** montada na base com protoboard. A escolha ficou óbvia quando olhei a chave seletora perto da porta USB da OPEN-SMART ONE SE: ela permite chavear toda a placa entre **5V e 3,3V**.

Muita gente alimenta o RC522 no pino `3.3V` do Arduino Uno e esquece que os pinos digitais (`9`, `10`, `11`, `12` e `13`) do Uno continuam falando em **5V**. Com a OPEN-SMART ONE SE chaveada em `3.3V`, tanto a alimentação quanto toda a comunicação SPI operam nativamente em 3,3V, sem precisar de divisor de tensão ou gambiarra com diodo.

## Solda primeiro, código depois

Outro detalhe que derruba qualquer teste de bancada: a maioria dos módulos RC522 (inclusive o kit vendido pela RoboCore [2]) vem com a barra de pinos solta no saquinho. Encostar os pinos nos furos sem soldar até acende o LED, mas os sinais de clock e dados falham na primeira leitura.

![Soldagem dos 8 pinos do módulo RFID-RC522 sob lupa de bancada](assets/IMG_8105.jpeg)

Com os 8 pinos devidamente soldados e a chave da placa em `3,3V`, liguei o circuito padrão de SPI (`RST` no pino `9`, `SDA` no `10`, `MOSI` no `11`, `MISO` no `12`, `SCK` no `13`, além de `3.3V` e `GND`). Ao abrir o Monitor Serial a `115200` baud, finalmente veio a resposta esperada:

`Versao do leitor RC522: Firmware Version: 0x92 = v2.0`

![Montagem final funcionando na protoboard com OPEN-SMART ONE SE em 3.3V e RC522](assets/IMG_8107.jpeg)

## O primeiro balde de água fria: 125 kHz não conversa com 13,56 MHz

Com o leitor vivo, aproximei a minha primeira tag mestre (`aglbrasil.com`) da antena. Nada. Nenhuma linha no Monitor Serial.

Fui pesquisar o modelo e descobri que ela opera em **125 kHz** (padrão de baixa frequência comum em fechaduras e portões). O RC522 opera exclusivamente em **13,56 MHz** (padrão ISO/IEC 14443 Tipo A, da família MIFARE) [2][3].

Pense nisso como tentar sintonizar uma rádio AM usando um receptor que só pega FM. Não é questão de código nem de biblioteca: a antena física da placa e o chip MFRC522 não conseguem nem energizar nem modular uma tag de 125 kHz. Para esse tipo de tag, você precisa de um leitor/gravador dedicado de 125 kHz (ou hardware multi-frequência) e de uma tag destino regravável `T5577`.

## O segundo aprendizado: ler os 16 setores não basta para clonar

Peguei então uma segunda tag mestre que eu sabia ser de **13,56 MHz**, junto com duas tags virgens da mesma frequência. Rodei o nosso sketch de diagnóstico usando a biblioteca `MFRC522` [1] e o resultado da tag mestre animou na hora:

- **UID:** `62 F2 09 7E` (`SAK: 0x08`, `MIFARE 1KB`)
- **Setores acessíveis com chave padrão (`FF FF FF FF FF FF`):** 16 de 16
- **Blocos de dados não-vazios:** `0`

Repare nesse último número: **zero blocos de dados gravados**. Isso significa que o sistema da porta não guarda créditos nem permissões dentro dos setores da tag. Ele olha apenas para o **UID** (`62 F2 09 7E`), que funciona como o "RG" do chaveiro.

As duas tags virgens também eram `MIFARE 1KB` (`SAK: 0x08`), com todos os 16 setores abertos usando a chave padrão e UIDs `2A CB 6E 15` e `BE B7 AA 29`. Tudo pronto para clonar, certo?

Escrevi um clonador em duas etapas no mesmo sketch (disponível no repositório do projeto [4]): ele lê os 64 blocos da tag mestre para a memória do Arduino, grava os blocos de dados na tag destino (pulando os *Sector Trailers* para não travar os *Access Bits* por acidente) e depois tenta gravar o **Bloco 0** (onde mora o UID) de dois jeitos:

1. **Modo CUID (Gen2):** escrita direta no Bloco 0 após autenticar o Setor 0.
2. **Modo Magic (Gen1a):** comando *backdoor* (`MIFARE_SetUid`) usado em tags chinesas regraváveis [1].

Na hora da gravação na tag virgem, os blocos de dados passaram sem erro. Mas, ao tentar alterar o Bloco 0, o leitor devolveu:

`Modo CUID recusado (A MIFARE PICC responded with NAK.). Tentando modo Magic Gen1a (backdoor)...`
`AVISO: Esta tag destino tem o UID travado de fabrica (nao e CUID nem Gen1a).`

![Detalhe da montagem na protoboard ao lado do chaveiro azul MIFARE Classic 1K](assets/IMG_8109.jpeg)

## "Tá, Bruno, mas e se eu tentar destravar o UID na força bruta?"

Essa foi a primeira pergunta que me passou pela cabeça. E a resposta técnica explica muita coisa sobre como essas tags funcionam por dentro.

Em uma tag MIFARE Classic 1K comum (como as que costumam acompanhar kits iniciantes [2]), o travamento do Bloco 0 não é uma senha esperando ser quebrada. Ele é gravado fisicamente no silício durante a fabricação (memória ROM / fusível). O chip simplesmente não possui o comando elétrico para apagar ou reescrever aqueles primeiros bytes, por isso devolve `NAK` imediatamente sem nem testar chave.

Tags **CUID (Gen2)** e **Magic (Gen1a)** só aceitam troca de UID porque são fabricadas com outro projeto de chip, usando memória EEPROM regravável também no Bloco 0.

E se a ideia for **emular** esse UID sem usar tag física? Com o RC522 também não dá: o MFRC522 só trabalha como leitor/gravador (PCD) e não tem modo de emulação de cartão (PICC). Para emular uma tag 13,56 MHz em hardware, seria preciso partir para um chip **PN532** ou um emulador dedicado como ChameleonUltra ou Proxmark3.

## O que essa bancada me deixou de lição

No fim, o projeto atingiu o objetivo técnico de ponta a ponta: a comunicação SPI está estável em 3,3V na OPEN-SMART ONE SE, o leitor está validado (`0x92`) e o código de leitura, inspeção e clonagem já suporta tanto CUID (Gen2) quanto Magic (Gen1a) [4].

Mas a prática mostrou dois filtros que evitam dor de cabeça antes mesmo de ligar o ferro de solda:

- **Confira a frequência antes da compra:** 125 kHz e 13,56 MHz são mundos separados fisicamente.
- **Tag "virgem" não significa "UID regravável":** tags MIFARE 1K comuns permitem gravar e regravar dados nos setores quantas vezes você quiser, mas o UID delas vem selado de fábrica. Se a fechadura valida só o UID e você não tem acesso para cadastrar uma tag nova no sistema dela, você precisa comprar especificamente tags **MIFARE 1K CUID (Gen2)** ou **Magic (Gen1a)**.

Todo o código fonte do leitor, diagnóstico e clonador está versionado no repositório do projeto no GitHub [4].

---

## Referências

- [1] Biblioteca MFRC522 para Arduino (`miguelbalboa/rfid`): https://github.com/miguelbalboa/rfid
- [2] RoboCore: Kit RFID MFRC522 (13,56 MHz): https://www.robocore.net/rfid/kit-rfid-mfrc522
- [3] RoboCore: Primeiros Passos com o RFID MIFARE MFRC522: https://www.robocore.net/tutoriais/primeiros-passos-com-o-rfid-mifare-mfrc522
- [4] Código-fonte e base de conhecimento deste projeto: https://github.com/brunonepomuceno/tag
