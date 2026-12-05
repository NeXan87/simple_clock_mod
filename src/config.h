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
