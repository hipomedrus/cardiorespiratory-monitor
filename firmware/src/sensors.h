/* Drivers from v0.8 and M7. One translation unit, shared GPIO1. */
#pragma once
#define PIN_CS 12
#define PIN_DRDY 10
#define PIN_START 8
#define PIN_RESET 7

#define CMD_RDATAC 0x10
#define CMD_SDATAC 0x11
#define CMD_RREG 0x20
#define CMD_WREG 0x40
#define EXPECTED_ID 0x73
static const struct device *const port = DEVICE_DT_GET(DT_NODELABEL(gpio1));


/* DK SPI3 pinctrl uses P1.15 SCLK, P1.14 MISO, P1.13 MOSI.
 * Mode 1, MSB first, 250 kHz. CS remains manually controlled.
 * Each register command byte takes 32 us, above the 4 tCLK decode time. */
static const struct device *const ads_spi = DEVICE_DT_GET(DT_NODELABEL(spi3));
static const struct spi_config ads_spi_config = {
    .frequency = 250000U,
    .operation = SPI_OP_MODE_MASTER | SPI_WORD_SET(8) |
                 SPI_MODE_CPHA | SPI_TRANSFER_MSB,
};

static int ads_select(void)
{
    int rc = gpio_pin_set_raw(port, PIN_CS, 0);
    k_busy_wait(10);
    return rc;
}

static int ads_deselect(int rc)
{
    k_busy_wait(15);
    int end = gpio_pin_set_raw(port, PIN_CS, 1);
    k_busy_wait(15);
    return rc < 0 ? rc : end;
}

/* A single hardware transfer clocks the whole command or conversion frame.
 * Keep CS low across all bytes and retain the ADS1292R CS setup/hold delays. */
static int ads_exchange(uint8_t *tx, uint8_t *rx, size_t len)
{
    struct spi_buf tx_buf = { .buf = tx, .len = len };
    const struct spi_buf_set tx_set = { .buffers = &tx_buf, .count = 1 };
    struct spi_buf rx_buf = { .buf = rx, .len = len };
    const struct spi_buf_set rx_set = { .buffers = &rx_buf, .count = 1 };

    int rc = ads_select();
    if (rc == 0)
        rc = spi_transceive(ads_spi, &ads_spi_config, &tx_set,
                            rx != NULL ? &rx_set : NULL);
    return ads_deselect(rc);
}

static int ads_command(uint8_t cmd)
{
    return ads_exchange(&cmd, NULL, 1);
}

static int ads_read_reg(uint8_t address, uint8_t *value)
{
    uint8_t tx[3] = { CMD_RREG | (address & 0x1F), 0x00, 0x00 };
    uint8_t rx[3];
    int rc = ads_exchange(tx, rx, sizeof(tx));
    if (rc == 0) *value = rx[2];
    return rc;
}

static int ads_gpio_init(void)
{
    if (!device_is_ready(port) || !device_is_ready(ads_spi)) return -ENODEV;
    const struct { gpio_pin_t pin; gpio_flags_t flags; } cfg[] = {
        {PIN_START, GPIO_OUTPUT_LOW},
        {PIN_CS, GPIO_OUTPUT_HIGH},
        {PIN_RESET, GPIO_OUTPUT_HIGH},
        {PIN_DRDY, GPIO_INPUT},
    };
    for (size_t i = 0; i < ARRAY_SIZE(cfg); ++i) {
        int rc = gpio_pin_configure(port, cfg[i].pin, cfg[i].flags);
        if (rc < 0) return rc;
    }
    return 0;
}

static int ads_reset(void)
{
    k_msleep(100);
    int rc = gpio_pin_set_raw(port, PIN_RESET, 0);
    if (rc < 0) return rc;
    k_busy_wait(20);
    rc = gpio_pin_set_raw(port, PIN_RESET, 1);
    k_msleep(100);
    return rc;
}

static int ads_write_reg(uint8_t address, uint8_t value)
{
    uint8_t tx[3] = { CMD_WREG | (address & 0x1F), 0x00, value };
    return ads_exchange(tx, NULL, sizeof(tx));
}

static int ads_read_frame(uint8_t raw[9])
{
    uint8_t tx[9] = {0};
    return ads_exchange(tx, raw, sizeof(tx));
}

static int set_verified(uint8_t addr, uint8_t value)
{
    uint8_t got = 0;
    int rc = ads_write_reg(addr, value);
    if (rc == 0) rc = ads_read_reg(addr, &got);
    if (rc == 0 && got != value) {
        printk("REG %02X: wanted %02X, got %02X\n", addr, value, got);
        return -EIO;
    }
    return rc;
}

#define ADDRESS 0x57
#define REG_STATUS1 0x00
#define REG_STATUS2 0x01
#define REG_INT1 0x02
#define REG_INT2 0x03
#define REG_FIFO_WR 0x04
#define REG_FIFO_OVF 0x05
#define REG_FIFO_RD 0x06
#define REG_FIFO_DATA 0x07
#define REG_FIFO_CFG 0x08
#define REG_MODE 0x09
#define REG_SPO2 0x0A
#define REG_RED 0x0C
#define REG_IR 0x0D
#define REG_ID 0xFF

#define MODE_SHDN 0x83
#define MODE_ACTIVE 0x03
#define MODE_MASK 0xC7
#define WARMUP 20u
#define INT_PIN 5u
#define NEAR_RAIL 249036u /* 95% of 18-bit full scale */
#define DEFAULT_PA 0x19 /* typ. 5 mA */
static const struct device *const bus = DEVICE_DT_GET(DT_NODELABEL(i2c1));
K_SEM_DEFINE(int_ready, 0, 1);
static atomic_t int_edges;
static bool int_available;
static struct gpio_callback int_callback;
static int read_bytes(uint8_t reg, uint8_t *out, size_t n)
{
    return i2c_write_read(bus, ADDRESS, &reg, 1, out, n);
}

static int set_reg(uint8_t reg, uint8_t val, uint8_t mask)
{
    uint8_t tx[] = { reg, val }, got = 0;
    int rc = i2c_write(bus, tx, sizeof(tx), ADDRESS);
    if (rc < 0) return rc;
    rc = read_bytes(reg, &got, 1);
    if (rc < 0) return rc;
    if ((got & mask) != (val & mask)) {
        printk("Readback mismatch R%02X E%02X A%02X\n",
               (unsigned)reg, (unsigned)val, (unsigned)got);
        return -EIO;
    }
    return 0;
}

static bool shutdown_sensor(void)
{
    bool ok = true;
    /* Attempt all three writes even if an earlier one fails. */
    if (set_reg(REG_MODE, MODE_SHDN, MODE_MASK) < 0) ok = false;
    if (set_reg(REG_RED, 0, 0xFF) < 0) ok = false;
    if (set_reg(REG_IR, 0, 0xFF) < 0) ok = false;
    if (set_reg(REG_INT1, 0, 0xE0) < 0) ok = false;
    if (set_reg(REG_INT2, 0, 0x02) < 0) ok = false;
    if (int_available && gpio_pin_interrupt_configure(port, INT_PIN, GPIO_INT_DISABLE) < 0) ok = false;
    return ok;
}

static void on_int(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
    ARG_UNUSED(dev); ARG_UNUSED(cb); ARG_UNUSED(pins);
    atomic_inc(&int_edges);
    k_sem_give(&int_ready);
}

static int init_sensor(void)
{
    if (!device_is_ready(port) || !device_is_ready(bus)) return -ENODEV;
    int rc;
    k_msleep(100);
    uint8_t id = 0;
    rc = read_bytes(REG_ID, &id, 1);
    if (rc < 0) return rc;
    if (id != 0x15) return -ENODEV;
    if (!int_available && gpio_pin_configure(port, INT_PIN, GPIO_INPUT | GPIO_PULL_UP) == 0) {
        gpio_init_callback(&int_callback, on_int, BIT(INT_PIN));
        int_available = gpio_add_callback(port, &int_callback) == 0;
    }
    if (!int_available) return -EIO;
    uint8_t reset[] = { REG_MODE, 0x40 };
    rc = i2c_write(bus, reset, sizeof(reset), ADDRESS);
    if (rc < 0) goto fail;
    for (unsigned i = 0; i < 20; ++i) {
        uint8_t mode = 0x40;
        k_msleep(5);
        rc = read_bytes(REG_MODE, &mode, 1);
        if (rc == 0 && !(mode & 0x40)) {
            k_msleep(30);
            return shutdown_sensor() ? 0 : -EIO;
        }
    }
    rc = -ETIMEDOUT;
fail:
    (void)shutdown_sensor();
    return rc;
}

static uint32_t unpack18(const uint8_t *raw)
{
    return (((uint32_t)raw[0] << 16) | ((uint32_t)raw[1] << 8) | raw[2]) & 0x3FFFF;
}

static int setup_capture(uint8_t pa, bool irq, int *idle, unsigned *pre_pwr)
{
    if (!shutdown_sensor()) return -EIO;
    const struct { uint8_t reg, val, mask; } configuration[] = {
        { REG_INT1, irq ? 0x40 : 0x00, 0xE0 },
        { REG_INT2, 0x00, 0x02 },
        { REG_FIFO_CFG, 0x0F, 0xFF },
        { REG_SPO2, 0x27, 0x7F }, /* 4096 nA, 100 Hz, 411 us, 18 bits */
        { REG_RED, pa, 0xFF }, { REG_IR, pa, 0xFF },
        { REG_FIFO_WR, 0, 0x1F },
        { REG_FIFO_OVF, 0, 0x1F },
        { REG_FIFO_RD, 0, 0x1F },
    };
    for (size_t i = 0; i < ARRAY_SIZE(configuration); ++i) {
        int rc = set_reg(configuration[i].reg, configuration[i].val, configuration[i].mask);
        if (rc < 0) return rc;
    }
    /* M6 saw two startup PWR_RDY flags at t=0 and INT low.
     * Drain old status separately while shutdown, log power-ready,
     * and require clean status plus verified config before acquisition.
     * A new PWR_RDY after activation still aborts the capture. */
    uint8_t s1 = 0, s2 = 0;
    int rc = 0;
    bool ready = false;
    for (unsigned attempt = 0; attempt < 5; ++attempt) {
        rc = read_bytes(REG_STATUS1, &s1, 1);
        if (rc < 0) return rc;
        if (s1 & 1) ++*pre_pwr;
        rc = read_bytes(REG_STATUS2, &s2, 1);
        if (rc < 0) return rc;
        k_msleep(10);
        *idle = int_available ? gpio_pin_get_raw(port, INT_PIN) : -1;
        if ((s1 & 0xE1) == 0 && (s2 & 0x02) == 0 && (!int_available || *idle == 1)) {
            ready = true;
            break;
        }
    }
    if (!ready) return -EIO;
    /* Detect lost configuration, including a reset during setup. */
    uint8_t got = 0;
    rc = read_bytes(REG_MODE, &got, 1);
    if (rc < 0 || (got & MODE_MASK) != MODE_SHDN) return rc < 0 ? rc : -EIO;
    for (size_t i = 0; i < ARRAY_SIZE(configuration); ++i) {
        rc = read_bytes(configuration[i].reg, &got, 1);
        if (rc < 0 || (got & configuration[i].mask) != (configuration[i].val & configuration[i].mask))
            return rc < 0 ? rc : -EIO;
    }
    k_sem_reset(&int_ready);
    atomic_clear(&int_edges);
    if (irq) {
        rc = gpio_pin_interrupt_configure(port, INT_PIN, GPIO_INT_EDGE_FALLING);
        if (rc < 0) return rc;
    }
    return set_reg(REG_MODE, MODE_ACTIVE, MODE_MASK);
}
