# Base de Conhecimento — Clonagem de Tags RFID (Arduino Uno + RC522)

Este documento reúne as informações técnicas essenciais sobre o hardware, ligações, bibliotecas, limitações e conceitos necessários para desenvolver o projeto de leitura e clonagem de tags RFID com **Arduino Uno** e **MFRC522**.

---

## 1. Hardware Utilizado

- **Microcontrolador:** Arduino Uno R3 (ATmega328P, lógica de 5V, comunicação SPI).
- **Leitor/Gravador RFID:** Módulo **RFID-RC522** (chip NXP MFRC522), operando na frequência **13.56 MHz** (padrão ISO/IEC 14443 Tipo A — família MIFARE).
- **Tags compatíveis:** Cartões, chaveiros e adesivos **13.56 MHz** (ex.: MIFARE Classic 1K/4K, MIFARE Ultralight, NTAG).
  - *Nota:* Tags de **125 kHz** (EM4100, T5577, comuns em alguns portões antigos) **não funcionam** com o RC522.

---

## 2. Esquema de Ligações (Pinagem SPI)

> **ATENÇÃO — Alimentação 3.3V:**
> O módulo RC522 funciona exclusivamente em **3.3V**. Ligá-lo ao pino `5V` do Arduino Uno pode danificar permanentemente o módulo.

| Pino no RC522 | Pino no Arduino Uno | Função |
| :--- | :--- | :--- |
| **3.3V** | `3.3V` | Alimentação |
| **GND** | `GND` | Terra comum |
| **RST** | Pino `9` | Reset do módulo |
| **SDA (SS)** | Pino `10` | Chip Select (SPI) |
| **MOSI** | Pino `11` | Dados Master → Slave (SPI) |
| **MISO** | Pino `12` | Dados Slave → Master (SPI) |
| **SCK** | Pino `13` | Clock (SPI) |
| **IRQ** | *(não conectar)* | Interrupção (opcional, não usada) |

---

## 3. Bibliotecas Necessárias

1. **`SPI.h`** — Biblioteca nativa da Arduino IDE para comunicação SPI.
2. **`MFRC522`** (por *GithubCommunity / miguelbalboa*) — Biblioteca principal para comunicação com o chip MFRC522.
   - **Instalação:** Na Arduino IDE, acesse **Sketch → Incluir Biblioteca → Gerenciar Bibliotecas...**, busque por `MFRC522` e instale a versão oficial da comunidade.

---

## 4. O que Precisamos Saber para Clonar uma Tag

### 4.1. UID vs. Dados dos Setores
Uma tag MIFARE Classic 1K possui **16 setores** (0 a 15), cada um com **4 blocos** de 16 bytes (64 blocos no total):
- **Bloco 0 (Setor 0):** Contém o **UID** (identificador único de 4 ou 7 bytes), o **BCC** (byte de verificação/checksum do UID) e dados do fabricante.
- **Blocos de dados:** Armazenam informações da aplicação (créditos, permissões, identificadores extras).
- **Trailer do setor (último bloco de cada setor):** Armazena as **Chaves A e B** (6 bytes cada) e os **Access Bits** (permissões de leitura/escrita daquele setor).

### 4.2. Tipos de Tags Destino (Virgens)
Para clonar uma tag completamente (incluindo o UID), o tipo da tag destino faz toda a diferença:

| Tipo de Tag Destino | Bloco 0 (UID) é gravável? | Como funciona |
| :--- | :--- | :--- |
| **MIFARE Classic comum** | **Não** (somente leitura de fábrica) | Só permite gravar os setores 1 a 15; não clona o UID. |
| **Magic Gen1a (UID Changeable)** | **Sim** (via comando *backdoor*) | Aceita comandos especiais (`MIFARE_SetUid` na lib `MFRC522`) para reescrever o Bloco 0 sem autenticação normal. |
| **Magic Gen2 / CUID** | **Sim** (escrita direta) | Permite gravar o Bloco 0 como se fosse um bloco comum, após autenticar o Setor 0 com a chave padrão. |

> **Importante sobre o BCC:** Em tags de UID de 4 bytes, o 5º byte do Bloco 0 é o **BCC** (`UID[0] ^ UID[1] ^ UID[2] ^ UID[3]`). Gravar um BCC incorreto no Bloco 0 pode inutilizar (*brickar*) uma tag CUID/Gen2.

### 4.3. Chaves de Autenticação (Key A / Key B)
- **Chave padrão de fábrica:** `FF FF FF FF FF FF`.
- Sistemas que validam **apenas o UID** (muitos controles de acesso simples) não exigem leitura dos setores protegidos — basta copiar o UID para uma tag Magic.
- Sistemas que validam **dados gravados nos setores** exigem conhecer as chaves A/B da tag original. Se as chaves forem customizadas e desconhecidas, o RC522 sozinho não consegue quebrar a criptografia (Crypto-1).

---

## 5. Prós e Contras desta Abordagem (Uno + RC522)

### Prós
- **Baixo custo e fácil acesso:** Componentes baratos e fáceis de encontrar.
- **Excelente para aprendizado:** Permite entender na prática como funciona o protocolo ISO 14443-A, SPI, setores, blocos e autenticação MIFARE.
- **Suficiente para tags simples:** Resolve perfeitamente clonagem de tags baseadas em UID ou com chaves padrão (`FF FF FF FF FF FF`).
- **Customizável:** Você pode adicionar botões, LEDs, buzzer ou display OLED para torná-lo portátil.

### Contras
- **Não funciona em 125 kHz:** Incompatível com tags de baixa frequência (EM4100/T5577).
- **Sem ataque criptográfico:** Não possui poder/suporte nativo para ataques como *Nested* ou *Darkside* para descobrir chaves desconhecidas (diferente de um Proxmark3 ou Flipper Zero).
- **Sensibilidade à distância e energia:** O RC522 tem antena pequena e alcance curto (~2 a 4 cm); conexões frouxas em protoboard causam falhas intermitentes.
- **Risco de travar tags CUID/Gen2:** Erro ao escrever o Bloco 0 (especialmente BCC ou *Access Bits* inválidos) pode bloquear permanentemente a tag destino.

---

## 6. Roteiro do Projeto

- [x] **Fase 0:** Documentação e base de conhecimento (`base-de-conhecimento.md`).
- [ ] **Fase 1 (Atual):** Sketch de diagnóstico em `tag/tag.ino` para validar a comunicação SPI com o RC522, identificar o tipo da tag, ler o UID, inspecionar o Bloco 0 e verificar quais setores usam chave padrão.
- [ ] **Fase 2:** Implementar a gravação/clonagem (via Monitor Serial ou botões/LEDs) de acordo com o tipo de tag virgem disponível (Gen1a ou CUID/Gen2).
