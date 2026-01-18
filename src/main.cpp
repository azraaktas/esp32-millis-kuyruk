/*
  ESP32 - millis tabanlı 4 görev + kuyruk
  
  Gözlem hedefi:
  - 10sn, 15sn, 20sn, 30sn periyotlarla 60. saniyede 4 görev birden çakışır.
  - 120. saniyede tekrar 4 görev birden çakışır.
  - 2 dk içinde hem ikili/üçlü çakışmalar hem de "4'lü büyük çakışma" net görülür.
*/

#include <Arduino.h>


static const int ledPin = 2;  

/* -------------------- LED zamanları (sayması kolay, hızlı da değil) -------------------- */
/* -------------------- LED zamanları (sunum için yavaş ve sayılabilir) -------------------- */
static const uint32_t LED_ACIK_MS      = 250;  // 0.25 sn ON
static const uint32_t LED_KAPALI_MS    = 250;  // 0.25 sn OFF  => 1 blink ~ 1 sn
static const uint32_t LED_ARABOSLUK_MS = 0;  // istekler arası ayrım YOK

/* -------------------- Görev yapısı -------------------- */
struct GorevBilgisi {
  const char* gorevAdi;
  uint32_t    periyotMs;
  uint32_t    sonrakiCalismaMs;
  uint8_t     yanipSonmeAdedi;
};

/*
  2 dk içinde tüm çakışmaları görebilmek için:
  - EKOK(10,15,20,30) = 60sn
  - 60. saniyede 4 görev birden çakışır -> kuyrukta 10 blink oluşur.
*/
static GorevBilgisi gorevler[] = {
  { "Gorev-1", 10000, 0, 1 },
  { "Gorev-2", 15000, 0, 2 },
  { "Gorev-3", 20000, 0, 3 },
  { "Gorev-4", 30000, 0, 4 },
};

static const int gorevSayisi = sizeof(gorevler) / sizeof(gorevler[0]);

/* -------------------- LED istek kuyruğu (ring buffer) -------------------- */
struct LedIstegi {
  uint8_t yanipSonmeAdedi;
};

static const uint8_t KUYRUK_KAPASITE = 32;
static LedIstegi ledKuyruk[KUYRUK_KAPASITE];
static uint8_t kuyrukBas = 0;
static uint8_t kuyrukSon = 0;
static uint8_t kuyrukAdet = 0;

static bool ledKuyrugaEkle(uint8_t adet) {
  if (kuyrukAdet >= KUYRUK_KAPASITE) {
    Serial.println("UYARI: LED kuyrugu dolu, istek atlandi!");
    return false;
  }
  ledKuyruk[kuyrukSon].yanipSonmeAdedi = adet;
  kuyrukSon = (uint8_t)((kuyrukSon + 1) % KUYRUK_KAPASITE);
  kuyrukAdet++;
  return true;
}

static bool ledKuyruktanAl(LedIstegi &istek) {
  if (kuyrukAdet == 0) return false;
  istek = ledKuyruk[kuyrukBas];
  kuyrukBas = (uint8_t)((kuyrukBas + 1) % KUYRUK_KAPASITE);
  kuyrukAdet--;
  return true;
}

/* -------------------- LED durum makinesi -------------------- */
static bool     ledIslemAktifMi = false;
static bool     ledDurumAcikMi  = false;
static uint16_t kalanDegisimSayisi = 0;     // 1 blink = ON+OFF = 2 değişim
static uint32_t sonrakiLedDegisimMs = 0;

static void ledServisiniCalistir(uint32_t simdiMs) {
  if (!ledIslemAktifMi) {
    LedIstegi yeniIstek;
    if (ledKuyruktanAl(yeniIstek)) {
      kalanDegisimSayisi = (uint16_t)(yeniIstek.yanipSonmeAdedi * 2);
      ledIslemAktifMi = true;
      ledDurumAcikMi = false;
      sonrakiLedDegisimMs = simdiMs; // hemen başla
    } else {
      digitalWrite(ledPin, LOW);
      return;
    }
  }

  if ((int32_t)(simdiMs - sonrakiLedDegisimMs) >= 0) {
    ledDurumAcikMi = !ledDurumAcikMi;
    digitalWrite(ledPin, ledDurumAcikMi ? HIGH : LOW);

    if (kalanDegisimSayisi > 0) kalanDegisimSayisi--;

    if (kalanDegisimSayisi == 0) {
      digitalWrite(ledPin, LOW);
      ledDurumAcikMi = false;
      ledIslemAktifMi = false;
      sonrakiLedDegisimMs = simdiMs + LED_ARABOSLUK_MS;
    } else {
      uint32_t bekleme = ledDurumAcikMi ? LED_ACIK_MS : LED_KAPALI_MS;
      sonrakiLedDegisimMs = simdiMs + bekleme;
    }
  }
}

/* -------------------- Görev çalıştırma -------------------- */
static void goreviCalistir(int gorevIndexi, uint32_t simdiMs) {
  GorevBilgisi &g = gorevler[gorevIndexi];

  
  Serial.print("Tetik: ");
  Serial.print(g.gorevAdi);
  Serial.print(" | periyot=");
  Serial.print(g.periyotMs);
  Serial.print("ms | istek=");
  Serial.print(g.yanipSonmeAdedi);
  Serial.print(" blink | t=");
  Serial.println(simdiMs);

  // Loop gecikse bile birikme yapmasın diye ileri saR
  do {
    g.sonrakiCalismaMs += g.periyotMs;
  } while ((int32_t)(simdiMs - g.sonrakiCalismaMs) >= 0);
}

/* -------------------- Çakışma seçici -------------------- */
static int zamaniGelenGorevSec(uint32_t simdiMs) {
  int secilenIndex = -1;
  uint32_t secilenZaman = 0;

  for (int i = 0; i < gorevSayisi; i++) {
    GorevBilgisi &g = gorevler[i];

    if ((int32_t)(simdiMs - g.sonrakiCalismaMs) >= 0) {
      if (secilenIndex == -1) {
        secilenIndex = i;
        secilenZaman = g.sonrakiCalismaMs;
      } else {
        if (g.sonrakiCalismaMs < secilenZaman) {
          secilenIndex = i;
          secilenZaman = g.sonrakiCalismaMs;
        } else if (g.sonrakiCalismaMs == secilenZaman) {
          if (i < secilenIndex) {
            secilenIndex = i;
            secilenZaman = g.sonrakiCalismaMs;
          }
        }
      }
    }
  }
  return secilenIndex;
}

void setup() {
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, LOW);

  Serial.begin(115200);
  delay(200);

  uint32_t baslangicMs = millis();

  for (int i = 0; i < gorevSayisi; i++) {
    gorevler[i].sonrakiCalismaMs = baslangicMs + gorevler[i].periyotMs;
  }

  Serial.println("Basladi: 4 gorev + millis + cakisma yonetimi + LED kuyruk");
  Serial.println("Periyotlar: 10sn / 15sn / 20sn / 30sn");
  Serial.println("60. saniyede 4'lu cakisma: toplam 10 blink (1+2+3+4)");
  Serial.println("120. saniyede tekrar 4'lu cakisma");
}

void loop() {
  uint32_t simdiMs = millis();

  uint8_t toplamBlink = 0;

  int secilen;
  while ((secilen = zamaniGelenGorevSec(simdiMs)) >= 0) {
    toplamBlink += gorevler[secilen].yanipSonmeAdedi;
    goreviCalistir(secilen, simdiMs);
  }

  // Aynı saniyede tetiklenen görevler TEK LED isteği
  if (toplamBlink > 0 && !ledIslemAktifMi && kuyrukAdet == 0) {
    ledKuyrugaEkle(toplamBlink);

    Serial.print(">>> TOPLAM BLINK = ");
    Serial.println(toplamBlink);
  }

  ledServisiniCalistir(simdiMs);
}
