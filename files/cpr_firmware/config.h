#pragma once
// =====================================================================
//  CPR machine - configuration. Pin numbers match the wiring PDF.
// =====================================================================

// ---- SAFETY SWITCH ------------------------------------------------------
// 0 = TEST MODE: every fault check, interlock and current/force limit is skipped,
//     start works without sensors, E-stop, cover or relay feedback. Bench testing ONLY.
// 1 = full safety (E-stop, cover, over-current, force, stall, relay checks, ...).
//     Set this back to 1 before the machine is ever used near a person.
#define SAFETY_ENABLED   0

// ---- network ---------------------------------------------------------
#define WIFI_SSID        "YOUR_WIFI"
#define WIFI_PASS        "YOUR_PASSWORD"
#define MQTT_HOST        "192.168.0.10"
#define MQTT_PORT        1883
#define MQTT_USER        ""          // leave empty for none
#define MQTT_PASS        ""
#define MQTT_TLS         0           // 1 = WiFiClientSecure (set the CA in main.cpp)
#define DEVICE_ID        "cpr01"

// ---- pins (Sheet 1 GPIO map) -----------------------------------------
#define PIN_SDA          21
#define PIN_SCL          22
#define PIN_RPWM         25
#define PIN_LPWM         26
#define PIN_EN           27          // -> E-stop blk 1 -> R_EN + L_EN
#define PIN_RELAY        23          // -> Q1 -> K1 coil
#define PIN_ESTOP_SENSE  39
#define PIN_HALL_REV     32
#define PIN_HALL_HOME    33
#define PIN_ACS          34
#define PIN_VBAT         35
#define PIN_VMOTOR       36
#define PIN_HX_DT        16
#define PIN_HX_SCK       17
#define PIN_ONEWIRE      4
#define PIN_LS_HOME      13
#define PIN_LS_COVER     14
#define PIN_HARDSTOP     19
#define PIN_BUZZER       18
#define PIN_BTN_START    5
#define PIN_BTN_MODE     0
#define PIN_BTN_ACK      12
#define PIN_LED_GREEN    2
#define PIN_LED_RED      15

#define HARDSTOP_ACTIVE_LEVEL  LOW     // check your roller-lever module
#define HALL_EDGE              FALLING // A3144 pulls low in front of the magnet

// ---- analog front end ------------------------------------------------
#define ACS_DIV          (10.0f / 14.7f)   // R11 / (R10 + R11)
#define ACS_MV_PER_A     40.0f             // ACS758-050B
#define BAT_DIV          (22.0f / 122.0f)  // R7 / (R6 + R7)
#define MOTV_DIV         (22.0f / 122.0f)  // R9 / (R8 + R9)

// ---- motion / control --------------------------------------------------
#define PWM_FREQ         20000
#define PWM_BITS         10
#define DUTY_MAX         0.90f
#define HOME_DUTY        0.25f
#define FF_DUTY_PER_RPM  0.0055f    // feed-forward guess: ~60 % duty at 110 rpm. TUNE.
#define KP               0.0040f    // duty per rpm of error. TUNE.
#define KI               0.0100f
#define DEPTH_SET_MM     50.0f      // crank-pin setting (stroke = 2 r)
#define SESSION_MAX_S    120        // proposal: two-minute cycle
#define VENT_PAUSE_S     5

// ---- safety limits -----------------------------------------------------
#define FORCE_SOFT_N     600.0f
#define FORCE_HARD_N     650.0f
#define TRAIN_SOFT_N     300.0f
#define TRAIN_HARD_N     350.0f
#define I_SOFT_A         22.0f
#define I_HARD_A         28.0f      // F1 is 30 A
#define VBAT_WARN        11.0f
#define VBAT_STOP        10.5f
#define MOTOR_TEMP_FAULT 85.0f
#define DISAGREE_MM      10.0f
#define DISAGREE_WINDOWS 3

// ---- IMU / ToF ---------------------------------------------------------
#define IMU_AXIS         2          // 0=X 1=Y 2=Z : the axis along the compression
#define IMU_SIGN         1.0f       // flip to -1 if reversed
#define IMU_FS           200.0f     // Hz (FIFO rate)
#define IMU_WIN          600        // 3 s
#define TOF_SCALE        1.0f       // calibrate against a ruler
#define I2C_HZ           100000
