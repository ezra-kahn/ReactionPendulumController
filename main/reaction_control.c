//
// Created by Ezra Kahn on 5/26/26.
//

#include "reaction_control.h"
#include <esp_log.h>
#include <esp_log_level.h>
#include <LED.h>

#include "vesc_uart.h"
#include <math.h>

static bool swing_up = true;
static bool braking = false;
static bool halted = true;

void update_indicator_led(void)
{
    if (halted)
    {
        clear_onboard_led();
    }
    else if (braking)
    {
        // BRAKING = RED
        set_onboard_led(255, 0, 0);
    } else if (swing_up)
    {
        // SWINGING = BLUE
        set_onboard_led(0, 0, 255);
    } else
    {
        // HOLDING = GREEN
        set_onboard_led(0, 255, 0);
    }
}

void set_braking(const bool brake)
{
    braking = brake;
    update_indicator_led();
}

bool is_halted()
{
    return halted;
}

bool is_swinging()
{
    return swing_up;
}

void set_halted(bool halt)
{
    halted = halt;
    update_indicator_led();
}

bool is_braking()
{
    return braking;
}

static bool is_kicking = false;

void kick(void)
{
   is_kicking = true;
}


void direction_change_handler(int dir) {
    if (!swing_up) return;
    if (dir > 0) {
        ESP_LOGI("DIRECTION", "Positive direction");
        // vesc_set_current(5.0f);

    } else {
        ESP_LOGI("DIRECTION", "Negative direction");
        // vesc_set_current(-5.0f);
    }
    print_values();
}

float get_top_angle(const float bottom_angle) {
    if (bottom_angle > 0)
    {
        return bottom_angle - (float) M_PI;
    } else {
        return bottom_angle + (float) M_PI;
    }
}

static float P = 7.0f;
static float D = 1.5f;

static float SWING_FACTOR = 0.5f;

static float SWING_ZONE = 0.5f;
static float HOLD_ZONE = 0.4f;

static float DEAD_BAND = 0.05f;
static float BASE_CURRENT = 0.4f;

static float DESATURATION_FAC = 0.5f;

void config_reaction_params(control_params_t* params)
{
    P = params->p;
    D = params->d;
    SWING_FACTOR = params->swing_fac;
    SWING_ZONE = params->swing_zone;
    HOLD_ZONE = params->hold_zone;
    DEAD_BAND = params->dead_band;
    BASE_CURRENT = params->base_current;
    DESATURATION_FAC = params->desat;
}

static int32_t rpm = 0;
void store_rpm(int32_t rpm_val)
{
    rpm = rpm_val;
}

void reaction_control_task(void* arg) {
    TickType_t last_wake_time = xTaskGetTickCount();
    update_indicator_led();

    while (true) {
        float bottom_angle = get_angle();
        float angle_error = get_top_angle(bottom_angle); // leftward from top is +

        if (halted)
        {
            vesc_set_current(0);
        }
        else if (braking)
        {
            vesc_set_current(-2.0f * get_vel());
        }
        else if (is_kicking) // kicks the pendulum
        {
            vesc_set_current(3.0f);
            vTaskDelay(pdMS_TO_TICKS(100));
            vesc_set_current(0.0f);
            is_kicking = false;
        }
        else if (swing_up) {
            if (angle_error < HOLD_ZONE && angle_error > -HOLD_ZONE)
            {
                swing_up = false; // switch to hold
                update_indicator_led();
                ESP_LOGI("REACTION_CONTROL", "HOLDING");
                continue; // DANGEROUS TO HAVE CONTINUE SKIP DELAY
            }

            // u = k(E_d - E) * omega * cos theta

            float theta = bottom_angle;
            float theta_dot = get_vel();

            float current_out = SWING_FACTOR * theta_dot * cos(theta);
            //ESP_LOGI("REPORT", "Angle: %d, Velo: %d", (int) (theta * 180 / M_PI), (int) (theta_dot * 180 / M_PI));

            //vesc_set_current(current_out);
            vesc_set_current(current_out);


        } else {
            if (angle_error > SWING_ZONE || angle_error < -SWING_ZONE) {
                swing_up = true; // revert to swing up
                update_indicator_led();
                ESP_LOGI("REACTION_CONTROL", "SWINGING");
                continue;
            }

            float theta = angle_error;
            float theta_dot = get_vel();

            float desat_current = 0.0f;
            if (rpm > 0)
            {
                desat_current = DESATURATION_FAC * rpm;
            }


            // output current:
            float u = - P * theta
                      - D * theta_dot
                      - desat_current;

            if (fabsf(u) < DEAD_BAND)
            {
                u = 0;
            } else
            {
                u += (u < 0.0f) ? -BASE_CURRENT : BASE_CURRENT;
            }

            vesc_set_current(u);
            //ESP_LOGI("REPORT", "Angle: %d, Velo: %d, Current: %.2f", (int) (theta * 180 / M_PI), (int) (theta_dot * 180 / M_PI), u);

        }
        vTaskDelayUntil(&last_wake_time, pdMS_TO_TICKS(5));
    }
}