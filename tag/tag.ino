#include <SPI.h>
#include <MFRC522.h>

// Pinos na OPEN-SMART ONE SE (em 3.3V) / Arduino Uno
constexpr uint8_t RST_PIN = 9;
constexpr uint8_t SS_PIN  = 10;

MFRC522 mfrc522(SS_PIN, RST_PIN);
MFRC522::MIFARE_Key defaultKey;

// Buffer da tag mestre (MIFARE Classic 1K = 64 blocos de 16 bytes = 1024 bytes)
byte masterData[64][16];
byte masterUid[4];
bool hasMaster = false;

enum Mode {
  MODE_IDLE,
  MODE_READ_MASTER,
  MODE_WRITE_CLONE,
  MODE_INSPECT
};

Mode currentMode = MODE_IDLE;

void printHex(const byte *buffer, byte size) {
  for (byte i = 0; i < size; i++) {
    if (buffer[i] < 0x10) Serial.print(F(" 0"));
    else Serial.print(F(" "));
    Serial.print(buffer[i], HEX);
  }
}

void printMenu() {
  Serial.println();
  Serial.println(F("========================================"));
  Serial.println(F("  Fase 2 - Clonador MIFARE 1K (RC522)"));
  Serial.println(F("========================================"));
  Serial.print(F("Tag mestre em memoria: "));
  if (hasMaster) {
    printHex(masterUid, 4);
    Serial.println();
  } else {
    Serial.println(F("NENHUMA"));
  }
  Serial.println(F("Comandos no Monitor Serial:"));
  Serial.println(F("  [1] Ler tag MESTRE"));
  Serial.println(F("  [2] Clonar para tag VIRGEM"));
  Serial.println(F("  [3] Inspecionar uma tag (somente leitura)"));
  Serial.println(F("----------------------------------------"));
}

bool waitForCard() {
  if (!mfrc522.PICC_IsNewCardPresent()) return false;
  if (!mfrc522.PICC_ReadCardSerial()) return false;
  return true;
}

bool isBlockAllZero(const byte *buf) {
  for (byte i = 0; i < 16; i++) {
    if (buf[i] != 0x00) return false;
  }
  return true;
}

void readMasterTag() {
  MFRC522::PICC_Type piccType = mfrc522.PICC_GetType(mfrc522.uid.sak);
  if (piccType != MFRC522::PICC_TYPE_MIFARE_1K) {
    Serial.print(F("Erro: tag nao e MIFARE 1KB (tipo: "));
    Serial.print(mfrc522.PICC_GetTypeName(piccType));
    Serial.println(F(")."));
    return;
  }

  if (mfrc522.uid.size != 4) {
    Serial.println(F("Erro: apenas UID de 4 bytes e suportado."));
    return;
  }

  memcpy(masterUid, mfrc522.uid.uidByte, 4);
  Serial.print(F("Lendo tag MESTRE UID:"));
  printHex(masterUid, 4);
  Serial.println();

  byte buffer[18];
  byte nonEmptyBlocks = 0;

  for (byte sector = 0; sector < 16; sector++) {
    byte firstBlock = sector * 4;
    MFRC522::StatusCode status = mfrc522.PCD_Authenticate(
      MFRC522::PICC_CMD_MF_AUTH_KEY_A,
      firstBlock,
      &defaultKey,
      &(mfrc522.uid)
    );

    if (status != MFRC522::STATUS_OK) {
      Serial.print(F("Falha ao autenticar setor "));
      Serial.print(sector);
      Serial.print(F(": "));
      Serial.println(mfrc522.GetStatusCodeName(status));
      hasMaster = false;
      return;
    }

    for (byte offset = 0; offset < 4; offset++) {
      byte blockAddr = firstBlock + offset;
      byte size = sizeof(buffer);
      status = mfrc522.MIFARE_Read(blockAddr, buffer, &size);
      if (status != MFRC522::STATUS_OK) {
        Serial.print(F("Falha ao ler bloco "));
        Serial.print(blockAddr);
        Serial.print(F(": "));
        Serial.println(mfrc522.GetStatusCodeName(status));
        hasMaster = false;
        return;
      }
      memcpy(masterData[blockAddr], buffer, 16);
      if (blockAddr != 0 && offset != 3 && !isBlockAllZero(masterData[blockAddr])) {
        nonEmptyBlocks++;
      }
    }
  }

  hasMaster = true;
  Serial.println(F("Leitura concluida com sucesso!"));
  Serial.print(F("  Bloco 0:"));
  printHex(masterData[0], 16);
  Serial.println();
  Serial.print(F("  Blocos de dados nao-vazios: "));
  Serial.println(nonEmptyBlocks);
  Serial.println(F("Agora envie [2] e aproxime a tag VIRGEM."));
}

void writeCloneTag() {
  MFRC522::PICC_Type piccType = mfrc522.PICC_GetType(mfrc522.uid.sak);
  if (piccType != MFRC522::PICC_TYPE_MIFARE_1K) {
    Serial.println(F("Erro: a tag destino nao e MIFARE 1KB."));
    return;
  }

  Serial.print(F("Tag destino detectada. UID atual:"));
  printHex(mfrc522.uid.uidByte, mfrc522.uid.size);
  Serial.println();

  // 1. Copia blocos de dados (pula Bloco 0 e Sector Trailers 3, 7, 11, ...)
  Serial.println(F("Gravando blocos de dados (setores 0 a 15)..."));
  for (byte sector = 0; sector < 16; sector++) {
    byte firstBlock = sector * 4;
    MFRC522::StatusCode status = mfrc522.PCD_Authenticate(
      MFRC522::PICC_CMD_MF_AUTH_KEY_A,
      firstBlock,
      &defaultKey,
      &(mfrc522.uid)
    );
    if (status != MFRC522::STATUS_OK) {
      Serial.print(F("Erro ao autenticar setor "));
      Serial.print(sector);
      Serial.print(F(": "));
      Serial.println(mfrc522.GetStatusCodeName(status));
      return;
    }

    for (byte offset = 0; offset < 3; offset++) {
      byte blockAddr = firstBlock + offset;
      if (blockAddr == 0) continue; // Bloco 0 será gravado no próximo passo

      status = mfrc522.MIFARE_Write(blockAddr, masterData[blockAddr], 16);
      if (status != MFRC522::STATUS_OK) {
        Serial.print(F("Erro ao gravar bloco "));
        Serial.print(blockAddr);
        Serial.print(F(": "));
        Serial.println(mfrc522.GetStatusCodeName(status));
        return;
      }
    }
  }
  Serial.println(F("Blocos de dados gravados com sucesso!"));

  // 2. Valida BCC do Bloco 0 antes de tentar gravar o UID
  byte bcc = masterData[0][0] ^ masterData[0][1] ^ masterData[0][2] ^ masterData[0][3];
  if (bcc != masterData[0][4]) {
    Serial.println(F("ERRO DE SEGURANCA: BCC do Bloco 0 invalido! Abortando gravacao de UID."));
    return;
  }

  // 3. Tenta gravar Bloco 0 como CUID (Gen2)
  Serial.println(F("Tentando gravar Bloco 0 (modo CUID / Gen2)..."));
  MFRC522::StatusCode status = mfrc522.PCD_Authenticate(
    MFRC522::PICC_CMD_MF_AUTH_KEY_A,
    0,
    &defaultKey,
    &(mfrc522.uid)
  );

  bool uidCloned = false;
  if (status == MFRC522::STATUS_OK) {
    status = mfrc522.MIFARE_Write(0, masterData[0], 16);
    if (status == MFRC522::STATUS_OK) {
      uidCloned = true;
      Serial.println(F("SUCESSO! Tag CUID (Gen2) clonada completamente (UID + dados)!"));
    } else {
      Serial.print(F("Modo CUID recusado ("));
      Serial.print(mfrc522.GetStatusCodeName(status));
      Serial.println(F("). Tentando modo Magic Gen1a (backdoor)..."));
    }
  }

  // 4. Se CUID falhou, tenta Magic Gen1a (backdoor)
  if (!uidCloned) {
    mfrc522.PICC_HaltA();
    mfrc522.PCD_StopCrypto1();
    delay(50);

    if (mfrc522.MIFARE_SetUid(masterUid, 4, false)) {
      uidCloned = true;
      Serial.println(F("SUCESSO! Tag Magic (Gen1a) clonada completamente (UID + dados)!"));
    } else {
      Serial.println(F("AVISO: Esta tag destino tem o UID travado de fabrica (nao e CUID nem Gen1a)."));
      Serial.println(F("Os dados dos setores foram copiados, mas o UID permaneceu o original."));
    }
  }

  if (uidCloned) {
    Serial.println(F("Envie [3] e aproxime a tag clonada para confirmar o novo UID!"));
  }
}

void inspectTag() {
  Serial.print(F("UID:"));
  printHex(mfrc522.uid.uidByte, mfrc522.uid.size);
  Serial.println();

  MFRC522::PICC_Type piccType = mfrc522.PICC_GetType(mfrc522.uid.sak);
  Serial.print(F("Tipo: "));
  Serial.println(mfrc522.PICC_GetTypeName(piccType));

  if (piccType == MFRC522::PICC_TYPE_MIFARE_1K) {
    byte buffer[18];
    for (byte sector = 0; sector < 16; sector++) {
      byte firstBlock = sector * 4;
      if (mfrc522.PCD_Authenticate(MFRC522::PICC_CMD_MF_AUTH_KEY_A, firstBlock, &defaultKey, &(mfrc522.uid)) != MFRC522::STATUS_OK) {
        Serial.print(F("Setor "));
        Serial.print(sector);
        Serial.println(F(": protegido"));
        break;
      }
      for (byte offset = 0; offset < 3; offset++) {
        byte blockAddr = firstBlock + offset;
        byte size = sizeof(buffer);
        if (mfrc522.MIFARE_Read(blockAddr, buffer, &size) == MFRC522::STATUS_OK) {
          if (blockAddr == 0 || !isBlockAllZero(buffer)) {
            Serial.print(F("  Bloco "));
            if (blockAddr < 10) Serial.print(F("0"));
            Serial.print(blockAddr);
            Serial.print(F(":"));
            printHex(buffer, 16);
            Serial.println();
          }
        }
      }
    }
  }
}

void setup() {
  Serial.begin(115200);
  while (!Serial) {
    ;
  }

  SPI.begin();
  mfrc522.PCD_Init();
  delay(50);

  for (byte i = 0; i < 6; i++) {
    defaultKey.keyByte[i] = 0xFF;
  }

  Serial.print(F("Leitor RC522: "));
  mfrc522.PCD_DumpVersionToSerial();
  printMenu();
}

void loop() {
  // Lê comandos do Monitor Serial
  if (Serial.available() > 0) {
    char cmd = Serial.read();
    if (cmd == '1') {
      currentMode = MODE_READ_MASTER;
      Serial.println(F("\n>> Modo LER MESTRE: aproxime a tag mestre..."));
    } else if (cmd == '2') {
      if (!hasMaster) {
        Serial.println(F("\nErro: leia primeiro a tag mestre com [1]!"));
      } else {
        currentMode = MODE_WRITE_CLONE;
        Serial.println(F("\n>> Modo CLONAR: aproxime a tag VIRGEM..."));
      }
    } else if (cmd == '3') {
      currentMode = MODE_INSPECT;
      Serial.println(F("\n>> Modo INSPECIONAR: aproxime uma tag..."));
    }
  }

  if (currentMode == MODE_IDLE) {
    return;
  }

  if (!waitForCard()) {
    return;
  }

  Serial.println();
  if (currentMode == MODE_READ_MASTER) {
    readMasterTag();
  } else if (currentMode == MODE_WRITE_CLONE) {
    writeCloneTag();
  } else if (currentMode == MODE_INSPECT) {
    inspectTag();
  }

  mfrc522.PICC_HaltA();
  mfrc522.PCD_StopCrypto1();

  currentMode = MODE_IDLE;
  printMenu();
  delay(500);
}
