// ================= ОТЛАДКА =================
// Общий выключатель отладочного вывода

#define DEBUG_MODE 1           // 1 = включена, 0 = выключена
#define DEBUG_BAUD_RATE 115200 // скорость Serial для отладки

// ================= КНОПКИ =================
// Три тактовые кнопки (UP, DOWN, SELECT), внешняя подтяжка 10 кОм к 5 В,
// кнопка замыкает на GND, RC-фильтр 100 нФ.

#define BUTTONS_UP_PIN 2     // D2, SW1
#define BUTTONS_DOWN_PIN 4   // D4, SW3
#define BUTTONS_SELECT_PIN 3 // D3, SW2
#define BUTTONS_TOTAL 3      // количество кнопок

#define BUTTONS_DEBOUNCE_MS 50 // антидребезг
#define BUTTONS_HOLD_MS 600    // таймаут удержания
#define BUTTONS_STEP_MS 200    // период импульсного удержания
#define BUTTONS_CLICK_MS 500   // таймаут ожидания повторных кликов

// ================= LIGHT SENSOR =================
// (фоторезистор на A3 — автоматическое приглушение индикаторов)

#define LIGHT_SENSOR_PIN                                                       \
  A3 // пин ADC: делитель 5В — R4 10к — A3 — фоторезистор — GND
#define LIGHT_SENSOR_UPDATE_MS 100  // период полного цикла усреднения, мс
#define LIGHT_SENSOR_SAMPLE_COUNT 8 // выборок на одно усреднение
#define LIGHT_SENSOR_SAMPLE_PAUSE_MS                                           \
  5 // пауза между выборками (C9 медленный, ~47 мс)
#define LIGHT_SENSOR_BRIGHT_MAX 255 // яркость индикаторов при ярком свете
#define LIGHT_SENSOR_BRIGHT_MIN 10  // яркость в полной темноте
#define LIGHT_SENSOR_ADC_BRIGHT 40  // нижняя граница ADC (яркий свет)
#define LIGHT_SENSOR_ADC_DARK 900   // верхняя граница ADC (полная темнота)
#define LIGHT_SENSOR_HYST_LEVEL                                                \
  100 // гистерезис выхода из состояния «полная темнота»
