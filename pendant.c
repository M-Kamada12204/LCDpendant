#include "Adafruit_TinyUSB.h"
#include "Adafruit_SPIFlash.h"
#include "SdFat.h"

// ESP32S3の内蔵フラッシュ設定
Adafruit_FlashTransport_ESP32 flashTransport;
Adafruit_SPIFlash flash(&flashTransport);

// ファイルシステムオブジェクト (SdFatを使用)
FatFileSystem fatfs;

// USBマスストレージ(MSC)オブジェクト
Adafruit_USBD_MSC usb_msc;

/* pin assign */
// RST - A0,D0,GPIO1
// DIN - D10 A10 MOSI GPIO9
// CLK - D8,A8,SCK,GPIO7
// CS  - A3,D3,GPIO4
// DC  - A4,D4,GPIO5

#define LED 21
#define RST 1
#define DIN 9
#define CLK 7
#define CS 4
#define DC 5
#define LCD_WIDTH 240
#define LCD_HEIGHT 240

// PCからの読み書きリクエスト用コールバック
int32_t msc_read_cb(uint32_t lba, void* buffer, uint32_t bufsize) {
  return flash.readBlocks(lba, (uint8_t*)buffer, bufsize / 512) ? bufsize : -1;
}

int32_t msc_write_cb(uint32_t lba, uint8_t* buffer, uint32_t bufsize) {
  return flash.writeBlocks(lba, buffer, bufsize / 512) ? bufsize : -1;
}

void msc_flush_cb(void) {
  flash.syncBlocks();
}

// --------------------------------------------------------------------+
// Setup & Loop
// --------------------------------------------------------------------+

void setup() {

  // ファイルを読み込む
  // 1. フラッシュメモリの初期化
  if (!flash.begin()) {
    Serial.println("Error: Flash memory could not be initialized.");
    while (1)
      ;
  }

  // 2. USBマスストレージの設定
  usb_msc.setID("Seeed", "XIAO S3 Storage", "1.0");
  usb_msc.setReadWriteCallback(msc_read_cb, msc_write_cb, msc_flush_cb);
  usb_msc.setCapacity(flash.size() / 512, 512);
  usb_msc.setUnitReady(true);
  usb_msc.begin();

  Serial.println("USB Mass Storage Device is ready!");

  /* SET FREQUENCY */
  setCpuFrequencyMhz(240);

  /* set serial settings */
  Serial.begin(115200);

  /* PIN MODE INITIALIZE */
  pinMode(LED, OUTPUT);
  pinMode(RST, OUTPUT);
  pinMode(DIN, OUTPUT);
  pinMode(CLK, OUTPUT);
  pinMode(CS, OUTPUT);
  pinMode(DC, OUTPUT);

  // LCDの初期設定を行う
  LCD_Init();

  // LCDの画面を白くする
  LCD_ClearWindow(0, 0, 240, 240, 0xFFFF);
  delay(1000);
  delay(1000);

  // 3. ファイルシステム(FatFs)をプログラム側で開始
  // PCが書き込んだ中身を読み取るためにマウントします
  if (!fatfs.begin(&flash)) {
    Serial.println("Error: Could not mount filesystem. (Maybe unformatted?)");
    LCD_ClearWindow(0, 0, 240, 240, 0b1111100000000000);
    // フォーマットされていない場合は、PCから一度フォーマットする必要があります
  } else {
    Serial.println("Filesystem mounted. Reading file...");
    readBMPFile("image.bmp");  // SdFatではパスの先頭に'/'は不要な場合が多いです
  }
}

void loop() {
  delay(10);
}


void readBMPFile(const char* path) {
  unsigned char x = 0;
  unsigned char y = 0;
  unsigned int rgb565_data = 0;

  Serial.printf("Opening file: %s\n", path);

  File32 file = fatfs.open(path, FILE_READ);
  if (!file) {
    Serial.println("- failed to open file. Check if file exists.");
    return;
  }

  uint8_t header[14];
  if (file.read(header, 14) != 14) {
    Serial.println("- failed to read header");
    file.close();
    return;
  }

  if (header[0] == 'B' && header[1] == 'M') {
    Serial.println("Success: BMP file detected!");
    uint32_t fileSize = *(uint32_t*)(&header[2]);
    Serial.printf("File Size from header: %u bytes\n", fileSize);

    // 24bitカラーデータの読み出し（オフセット54へ移動）
    if (file.seek(54)) {
      uint8_t rgb[3];
      for (y = 239; y >= 0; y--) {
        for (x = 0; x < 240; x++) {

          if (file.read(rgb, 3) == 3) {
            Serial.printf("First Pixel Color -> R:%d, G:%d, B:%d\n", rgb[2], rgb[1], rgb[0]);
            // LCD_ClearWindow(0, 0, 240, 240, 0b0000011111100000);

            rgb565_data = ((((unsigned int)rgb[2] & 0xF8) << 8) | (((unsigned int)rgb[1] & 0xFC) << 3) | (((unsigned int)rgb[0] & 0xF8) >> 3));
            LCD_ClearWindow(x, y, x + 1, y + 1, rgb565_data);
          }
        }
      }
    }
  } else {
    Serial.println("Not a valid BMP file.");
    LCD_ClearWindow(0, 0, 240, 240, 0b0000000000011111);
  }

  file.close();
}

void LCD_WriteData_Byte(unsigned char data) {
  digitalWrite(CS, LOW);
  digitalWrite(DC, HIGH);
  SPI_Byte_White(data);
  digitalWrite(CS, HIGH);
}

void LCD_WriteData_Word(unsigned int data) {
  digitalWrite(CS, LOW);
  digitalWrite(DC, HIGH);
  SPI_Word_Write(data);
  digitalWrite(CS, HIGH);
}

void LCD_WriteReg(unsigned char data) {
  digitalWrite(CS, LOW);
  digitalWrite(DC, LOW);
  SPI_Byte_White(data);
  digitalWrite(CS, HIGH);
}

void SPI_Byte_White(unsigned char spi_data) {
  unsigned char i = 0;

  for (i = 0; i < 8; i++) {
    digitalWrite(CLK, LOW);

    if (((spi_data << i) & 0x80) != 0) {
      digitalWrite(DIN, HIGH);
    } else {
      digitalWrite(DIN, LOW);
    }

    digitalWrite(CLK, HIGH);
    digitalWrite(CLK, LOW);
  }
}

void SPI_Word_Write(unsigned int spi_data) {
  unsigned char i = 0;
  unsigned char high_data = 0;
  unsigned char low_data = 0;

  /* separete two 8bit data */
  high_data = ((spi_data & 0xFF00) >> 8);
  low_data = (spi_data & 0x00FF);

  SPI_Byte_White(high_data);
  SPI_Byte_White(low_data);
}

static void LCD_Reset(void) {
  digitalWrite(CS, LOW);
  delay(100);
  digitalWrite(RST, LOW);
  delay(100);
  digitalWrite(RST, HIGH);
  delay(100);
}

void LCD_Init(void) {
  LCD_Reset();

  //************* Start Initial Sequence **********//

  LCD_WriteReg(0xEF);
  LCD_WriteReg(0xEB);
  LCD_WriteData_Byte(0x14);

  LCD_WriteReg(0xFE);
  LCD_WriteReg(0xEF);

  LCD_WriteReg(0xEB);
  LCD_WriteData_Byte(0x14);

  LCD_WriteReg(0x84);
  LCD_WriteData_Byte(0x40);

  LCD_WriteReg(0x85);
  LCD_WriteData_Byte(0xFF);

  LCD_WriteReg(0x86);
  LCD_WriteData_Byte(0xFF);

  LCD_WriteReg(0x87);
  LCD_WriteData_Byte(0xFF);

  LCD_WriteReg(0x88);
  LCD_WriteData_Byte(0x0A);

  LCD_WriteReg(0x89);
  LCD_WriteData_Byte(0x21);

  LCD_WriteReg(0x8A);
  LCD_WriteData_Byte(0x00);

  LCD_WriteReg(0x8B);
  LCD_WriteData_Byte(0x80);

  LCD_WriteReg(0x8C);
  LCD_WriteData_Byte(0x01);

  LCD_WriteReg(0x8D);
  LCD_WriteData_Byte(0x01);

  LCD_WriteReg(0x8E);
  LCD_WriteData_Byte(0xFF);

  LCD_WriteReg(0x8F);
  LCD_WriteData_Byte(0xFF);

  LCD_WriteReg(0xB6);
  LCD_WriteData_Byte(0x00);
  LCD_WriteData_Byte(0x20);

  LCD_WriteReg(0x36);
  LCD_WriteData_Byte(0x08);

  LCD_WriteReg(0x3A);
  LCD_WriteData_Byte(0x05);

  LCD_WriteReg(0x90);
  LCD_WriteData_Byte(0x08);
  LCD_WriteData_Byte(0x08);
  LCD_WriteData_Byte(0x08);
  LCD_WriteData_Byte(0x08);

  LCD_WriteReg(0xBD);
  LCD_WriteData_Byte(0x06);

  LCD_WriteReg(0xBC);
  LCD_WriteData_Byte(0x00);

  LCD_WriteReg(0xFF);
  LCD_WriteData_Byte(0x60);
  LCD_WriteData_Byte(0x01);
  LCD_WriteData_Byte(0x04);

  LCD_WriteReg(0xC3);
  LCD_WriteData_Byte(0x13);
  LCD_WriteReg(0xC4);
  LCD_WriteData_Byte(0x13);

  LCD_WriteReg(0xC9);
  LCD_WriteData_Byte(0x22);

  LCD_WriteReg(0xBE);
  LCD_WriteData_Byte(0x11);

  LCD_WriteReg(0xE1);
  LCD_WriteData_Byte(0x10);
  LCD_WriteData_Byte(0x0E);

  LCD_WriteReg(0xDF);
  LCD_WriteData_Byte(0x21);
  LCD_WriteData_Byte(0x0c);
  LCD_WriteData_Byte(0x02);

  LCD_WriteReg(0xF0);
  LCD_WriteData_Byte(0x45);
  LCD_WriteData_Byte(0x09);
  LCD_WriteData_Byte(0x08);
  LCD_WriteData_Byte(0x08);
  LCD_WriteData_Byte(0x26);
  LCD_WriteData_Byte(0x2A);

  LCD_WriteReg(0xF1);
  LCD_WriteData_Byte(0x43);
  LCD_WriteData_Byte(0x70);
  LCD_WriteData_Byte(0x72);
  LCD_WriteData_Byte(0x36);
  LCD_WriteData_Byte(0x37);
  LCD_WriteData_Byte(0x6F);

  LCD_WriteReg(0xF2);
  LCD_WriteData_Byte(0x45);
  LCD_WriteData_Byte(0x09);
  LCD_WriteData_Byte(0x08);
  LCD_WriteData_Byte(0x08);
  LCD_WriteData_Byte(0x26);
  LCD_WriteData_Byte(0x2A);

  LCD_WriteReg(0xF3);
  LCD_WriteData_Byte(0x43);
  LCD_WriteData_Byte(0x70);
  LCD_WriteData_Byte(0x72);
  LCD_WriteData_Byte(0x36);
  LCD_WriteData_Byte(0x37);
  LCD_WriteData_Byte(0x6F);

  LCD_WriteReg(0xED);
  LCD_WriteData_Byte(0x1B);
  LCD_WriteData_Byte(0x0B);

  LCD_WriteReg(0xAE);
  LCD_WriteData_Byte(0x77);

  LCD_WriteReg(0xCD);
  LCD_WriteData_Byte(0x63);


  LCD_WriteReg(0x70);
  LCD_WriteData_Byte(0x07);
  LCD_WriteData_Byte(0x07);
  LCD_WriteData_Byte(0x04);
  LCD_WriteData_Byte(0x0E);
  LCD_WriteData_Byte(0x0F);
  LCD_WriteData_Byte(0x09);
  LCD_WriteData_Byte(0x07);
  LCD_WriteData_Byte(0x08);
  LCD_WriteData_Byte(0x03);

  LCD_WriteReg(0xE8);
  LCD_WriteData_Byte(0x34);

  LCD_WriteReg(0x62);
  LCD_WriteData_Byte(0x18);
  LCD_WriteData_Byte(0x0D);
  LCD_WriteData_Byte(0x71);
  LCD_WriteData_Byte(0xED);
  LCD_WriteData_Byte(0x70);
  LCD_WriteData_Byte(0x70);
  LCD_WriteData_Byte(0x18);
  LCD_WriteData_Byte(0x0F);
  LCD_WriteData_Byte(0x71);
  LCD_WriteData_Byte(0xEF);
  LCD_WriteData_Byte(0x70);
  LCD_WriteData_Byte(0x70);

  LCD_WriteReg(0x63);
  LCD_WriteData_Byte(0x18);
  LCD_WriteData_Byte(0x11);
  LCD_WriteData_Byte(0x71);
  LCD_WriteData_Byte(0xF1);
  LCD_WriteData_Byte(0x70);
  LCD_WriteData_Byte(0x70);
  LCD_WriteData_Byte(0x18);
  LCD_WriteData_Byte(0x13);
  LCD_WriteData_Byte(0x71);
  LCD_WriteData_Byte(0xF3);
  LCD_WriteData_Byte(0x70);
  LCD_WriteData_Byte(0x70);

  LCD_WriteReg(0x64);
  LCD_WriteData_Byte(0x28);
  LCD_WriteData_Byte(0x29);
  LCD_WriteData_Byte(0xF1);
  LCD_WriteData_Byte(0x01);
  LCD_WriteData_Byte(0xF1);
  LCD_WriteData_Byte(0x00);
  LCD_WriteData_Byte(0x07);

  LCD_WriteReg(0x66);
  LCD_WriteData_Byte(0x3C);
  LCD_WriteData_Byte(0x00);
  LCD_WriteData_Byte(0xCD);
  LCD_WriteData_Byte(0x67);
  LCD_WriteData_Byte(0x45);
  LCD_WriteData_Byte(0x45);
  LCD_WriteData_Byte(0x10);
  LCD_WriteData_Byte(0x00);
  LCD_WriteData_Byte(0x00);
  LCD_WriteData_Byte(0x00);

  LCD_WriteReg(0x67);
  LCD_WriteData_Byte(0x00);
  LCD_WriteData_Byte(0x3C);
  LCD_WriteData_Byte(0x00);
  LCD_WriteData_Byte(0x00);
  LCD_WriteData_Byte(0x00);
  LCD_WriteData_Byte(0x01);
  LCD_WriteData_Byte(0x54);
  LCD_WriteData_Byte(0x10);
  LCD_WriteData_Byte(0x32);
  LCD_WriteData_Byte(0x98);

  LCD_WriteReg(0x74);
  LCD_WriteData_Byte(0x10);
  LCD_WriteData_Byte(0x85);
  LCD_WriteData_Byte(0x80);
  LCD_WriteData_Byte(0x00);
  LCD_WriteData_Byte(0x00);
  LCD_WriteData_Byte(0x4E);
  LCD_WriteData_Byte(0x00);

  LCD_WriteReg(0x98);
  LCD_WriteData_Byte(0x3e);
  LCD_WriteData_Byte(0x07);

  LCD_WriteReg(0x35);
  LCD_WriteReg(0x21);

  LCD_WriteReg(0x11);
  delay(120);
  LCD_WriteReg(0x29);
  delay(20);

  /*************************/
}


/******************************************************************************
function: Set the cursor position
parameter :
    Xstart:   Start unsigned char x coordinate
    Ystart:   Start unsigned char y coordinate
    Xend  :   End unsigned char coordinates
    Yend  :   End unsigned char coordinatesen
******************************************************************************/
void LCD_SetCursor(unsigned char Xstart, unsigned char Ystart, unsigned char Xend, unsigned char Yend) {
  LCD_WriteReg(0x2a);
  LCD_WriteData_Byte(0x00);
  LCD_WriteData_Byte(Xstart);
  LCD_WriteData_Byte(0x00);
  LCD_WriteData_Byte(Xend);

  LCD_WriteReg(0x2b);
  LCD_WriteData_Byte(0x00);
  LCD_WriteData_Byte(Ystart);
  LCD_WriteData_Byte(0x00);
  LCD_WriteData_Byte(Yend);

  LCD_WriteReg(0x2c);
}

/******************************************************************************
function: Clear screen function, refresh the screen to a certain color
parameter :
    Color :   The color you want to clear all the screen
******************************************************************************/
void LCD_Clear(unsigned char Color) {
  unsigned char i, j;
  LCD_SetCursor(0, 0, LCD_WIDTH - 1, LCD_HEIGHT - 1);
  for (i = 0; i < LCD_WIDTH; i++) {
    for (j = 0; j < LCD_HEIGHT; j++) {
      LCD_WriteData_Word(Color);
    }
  }
}

/******************************************************************************
function: Refresh a certain area to the same color
parameter :
    Xstart:   Start unsigned char x coordinate
    Ystart:   Start unsigned char y coordinate
    Xend  :   End unsigned char coordinates
    Yend  :   End unsigned char coordinates
    color :   Set the color
******************************************************************************/
void LCD_ClearWindow(unsigned char Xstart, unsigned char Ystart, unsigned char Xend, unsigned char Yend, unsigned int color) {
  unsigned char i, j;
  LCD_SetCursor(Xstart, Ystart, Xend - 1, Yend - 1);
  for (i = Ystart; i <= Yend - 1; i++) {
    for (j = Xstart; j <= Xend - 1; j++) {
      LCD_WriteData_Word(color);
    }
  }
}

/******************************************************************************
function: Set the color of an area
parameter :
    Xstart:   Start unsigned char x coordinate
    Ystart:   Start unsigned char y coordinate
    Xend  :   End unsigned char coordinates
    Yend  :   End unsigned char coordinates
    Color :   Set the color
******************************************************************************/
void LCD_SetWindowColor(unsigned char Xstart, unsigned char Ystart, unsigned char Xend, unsigned char Yend, unsigned char Color) {
  LCD_SetCursor(Xstart, Ystart, Xend, Yend);
  LCD_WriteData_Word(Color);
}

/******************************************************************************
function: Draw a word
parameter :
    X     :   Set the X coordinate
    Y     :   Set the Y coordinate
    Color :   Set the color
******************************************************************************/
void LCD_SetWord(unsigned char x, unsigned char y, unsigned char Color) {
  LCD_SetCursor(x, y, x, y);
  LCD_WriteData_Word(Color);
}
