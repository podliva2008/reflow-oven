#include <Arduino.h>
#include <FastLED.h>

// === НАСТРОЙКИ ===
#define LED_PIN     12      // Пин подключения (GPIO 12)
#define NUM_LEDS    2       // Количество светодиодов
#define LED_TYPE    WS2812B // Тип чипа (WS2812 / WS2812B)
#define COLOR_ORDER GRB     // Порядок цветов (для большинства WS2812 это GRB)
#define BRIGHTNESS  50      // Яркость (0-255), не ставь сразу 255 чтобы не слепило

CRGB leds[NUM_LEDS];

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("\n=================================");
  Serial.println("    ТЕСТ СВЕТОДИОДОВ WS2812     ");
  Serial.println("=================================");
  Serial.printf("[INIT] Пин: GPIO %d | Кол-во LED: %d\n", LED_PIN, NUM_LEDS);

  // Инициализация светодиодной ленты/модуля
  FastLED.addLeds<LED_TYPE, LED_PIN, COLOR_ORDER>(leds, NUM_LEDS);
  FastLED.setBrightness(BRIGHTNESS);
  FastLED.clear();
  FastLED.show();

  Serial.println("[TEST 1] Включаем 1-й (правый) — КРАСНЫЙ, 2-й (левый) — СИНИЙ");
  leds[0] = CRGB::Red;  // 1-й светодиод (индекс 0)
  leds[1] = CRGB::Blue; // 2-й светодиод (индекс 1)
  FastLED.show();
  delay(2000);

  Serial.println("[TEST 2] Включаем 1-й (правый) — ЗЕЛЕНЫЙ, 2-й (левый) — ЖЕЛТЫЙ");
  leds[0] = CRGB::Green;
  leds[1] = CRGB::Yellow;
  FastLED.show();
  delay(2000);

  Serial.println("[SYSTEM] Запуск циклического теста...\n");
}

void loop() {
  // --- Режим 1: Правый горит Красным, Левый - Зеленым ---
  Serial.println("[LOG] 1-й (Правый): КРАСНЫЙ  | 2-й (Левый): ЗЕЛЕНЫЙ");
  leds[0] = CRGB::Red;
  leds[1] = CRGB::Green;
  FastLED.show();
  delay(1000);

  // --- Режим 2: Правый горит Зеленым, Левый - Красным ---
  Serial.println("[LOG] 1-й (Правый): ЗЕЛЕНЫЙ  | 2-й (Левый): КРАСНЫЙ");
  leds[0] = CRGB::Green;
  leds[1] = CRGB::Red;
  FastLED.show();
  delay(1000);

  // --- Режим 3: Оба мигают БЕЛЫМ ---
  Serial.println("[LOG] Оба светодиода: БЕЛЫЙ");
  leds[0] = CRGB::White;
  leds[1] = CRGB::White;
  FastLED.show();
  delay(500);

  // Выключение
  FastLED.clear();
  FastLED.show();
  delay(500);
}