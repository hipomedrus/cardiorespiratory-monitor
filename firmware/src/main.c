#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/assigned_numbers.h>
#include <zephyr/sys/util.h>

#define PIN_MAIN   2  /* P1.02 */
#define PIN_BT_OK  3  /* P1.03 */
#define PIN_ADV_OK 4  /* P1.04 */
#define PIN_ERROR  5  /* P1.05 */

static const struct device *const debug_gpio =
    DEVICE_DT_GET(DT_NODELABEL(gpio1));

static const struct bt_data ad[] = {
    BT_DATA_BYTES(BT_DATA_FLAGS,
                  BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR),
    BT_DATA(BT_DATA_NAME_COMPLETE,
            "CRM_DIAG", sizeof("CRM_DIAG") - 1),
};

int main(void)
{
    if (!device_is_ready(debug_gpio)) {
        return 0;
    }

    /* Dört işareti başlangıçta LOW yap. */
    for (gpio_pin_t pin = PIN_MAIN; pin <= PIN_ERROR; pin++) {
        int err = gpio_pin_configure(debug_gpio, pin,
                                     GPIO_OUTPUT_LOW);
        if (err != 0) {
            return 0;
        }
    }

    /* main() çalışıyor. */
    gpio_pin_set_raw(debug_gpio, PIN_MAIN, 1);

    int err = bt_enable(NULL);

    if (err == 0) {
        /* Bluetooth başlatıldı. */
        gpio_pin_set_raw(debug_gpio, PIN_BT_OK, 1);

        err = bt_le_adv_start(BT_LE_ADV_NCONN,
                              ad, ARRAY_SIZE(ad),
                              NULL, 0);

        if (err == 0) {
            /* Yayın başlatma çağrısı başarılı. */
            gpio_pin_set_raw(debug_gpio, PIN_ADV_OK, 1);
        }
    }

    if (err != 0) {
        /* Bluetooth çağrılarından biri hata döndürdü. */
        gpio_pin_set_raw(debug_gpio, PIN_ERROR, 1);
    }

    while (1) {
        k_sleep(K_SECONDS(1));
    }

    return 0;
}
