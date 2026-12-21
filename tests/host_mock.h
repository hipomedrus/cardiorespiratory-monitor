/* Minimal host doubles for exercising actual firmware paths. Not an SDK. */
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>
#include <errno.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#define CONFIG_BT_DEVICE_NAME "ENS491_DUAL_1"
#define ARG_UNUSED(x) (void)(x)
#define ARRAY_SIZE(x) (sizeof(x)/sizeof((x)[0]))
#define BIT(x) (1U<<(x))
#define MIN(x,y) ((x)<(y)?(x):(y))
#define printk(...) ((void)0)
#define K_FOREVER -1
#define K_NO_WAIT 0
#define K_MSEC(t) (t)
#define K_THREAD_DEFINE(...)
#define K_WORK_DEFINE(x,fn) struct k_work x
#define K_MUTEX_DEFINE(x) int x
#define K_SEM_DEFINE(x,...) int x
#define k_sem_give(x) (*(x)=1)
#define k_sem_reset(x) (*(x)=0)
static int k_sem_take(int *s,int d) { int v=*s; *s=0; return v?0:-1; }
#define k_mutex_lock(...) ((void)0)
#define k_mutex_unlock(...) ((void)0)
#define k_work_submit(...) ((void)0)
struct k_work { int data; };
typedef int32_t atomic_t;
#define atomic_get(p) (*(p))
#define atomic_clear(p) (*(p)=0)
#define atomic_set(p,x) (*(p)=(x))
#define atomic_add(p,x) (*(p)+=(x))
#define atomic_inc(p) ((*(p))++)
static bool atomic_cas(int *p,int a,int b) { if(*p!=a)return false; *p=b;return true; }
static uint64_t ticks;
#define k_uptime_get() (ticks/1000)
#define k_uptime_ticks() ticks
#define k_ticks_to_us_floor64(t) (t)
#define k_msleep(t) (ticks+=(t)*1000)
#define k_busy_wait(t) (ticks+=(t))
struct mq { uint8_t *mem; unsigned size,capacity,n; };
#define K_MSGQ_DEFINE(n,s,c,a) static uint8_t n##_data[(s)*(c)]; struct mq n={n##_data,s,c,0}
#define k_msgq_purge(q) ((q)->n=0)
#define k_msgq_num_used_get(q) ((q)->n)
static int k_msgq_put(struct mq*q,const void*p,int timeout){
    if(q->n==q->capacity)return -1;
    memcpy(q->mem+q->n++*q->size,p,q->size);return 0;
}
static int k_msgq_get(struct mq*q,void*p,int timeout) {
    if(!q->n)return -1;
    memcpy(p,q->mem,q->size);
    memmove(q->mem,q->mem+q->size,--q->n*q->size);return 0;
}
struct device { int x; };
static struct device mock_dev;
#define DEVICE_DT_GET(n) (&mock_dev)
#define device_is_ready(d) 1
struct gpio_callback {int x;};
struct gpio_dt_spec {int x;};
typedef unsigned gpio_pin_t;
typedef unsigned gpio_flags_t;
#define GPIO_DT_SPEC_GET(...) {0}
#define GPIO_OUTPUT_HIGH 1
#define GPIO_OUTPUT_LOW 0
#define GPIO_INPUT 2
#define GPIO_PULL_UP 4
#define GPIO_INT_DISABLE 8
#define GPIO_INT_EDGE_FALLING 16
#define gpio_pin_configure(...) 0
#define gpio_pin_set_raw(...) 0
#define gpio_pin_get_raw(...) 1
#define gpio_init_callback(...) ((void)0)
#define gpio_add_callback(...) 0
#define gpio_is_ready_dt(...) 1
#define gpio_pin_set_dt(...) ((void)0)
#define gpio_pin_get_dt(...) 0
#define gpio_pin_configure_dt(...) 0
#define gpio_pin_interrupt_configure(...) 0
#define SPI_OP_MODE_MASTER 1
#define SPI_WORD_SET(n) (n)
#define SPI_MODE_CPHA 2
#define SPI_TRANSFER_MSB 0
struct spi_config {int frequency,operation;};
struct spi_buf { void *buf; size_t len; };
struct spi_buf_set {const struct spi_buf *buffers; size_t count;};
static uint8_t ads_regs[256]={0x73},max_regs[256]={[255]=0x15};
static int spi_transceive(const struct device*d,const struct spi_config*c,
                          const struct spi_buf_set*t,const struct spi_buf_set*r) {
    uint8_t *p=t->buffers->buf;
    if(t->buffers->len==3) {
        if((p[0]&0xe0)==0x40) ads_regs[p[0]&31]=p[2];
        else ((uint8_t*)r->buffers->buf)[2]=ads_regs[p[0]&31];
    }
    return 0;
}
static int i2c_write(const struct device*d,const uint8_t*p,size_t n,unsigned addr) {
    max_regs[p[0]]=(p[0]==9&&p[1]==0x40)?0:p[1];return 0;
}
static int i2c_write_read(const struct device*d,unsigned addr,const uint8_t*reg,size_t nr,
                          uint8_t*out,size_t n) {
    memcpy(out,max_regs+*reg,n);return 0;
}
struct bt_conn { int mtu,security,subscribed,tx_fail; };
struct bt_gatt_attr { int x; };
struct bt_data {int x;};
#define BT_GATT_SERVICE_DEFINE(n,...) struct { struct bt_gatt_attr attrs[10]; } n
#define BT_CONN_CB_DEFINE(n) struct { void (*connected)(struct bt_conn*,uint8_t); void (*disconnected)(struct bt_conn*,uint8_t);void (*recycled)(void); } n
#define BT_GATT_ERR(v) (-1)
#define BT_SECURITY_L2 2
#define BT_DATA_BYTES(...) {0}
#define BT_DATA(...) {0}
#define bt_conn_get_security(c) ((c)->security)
#define bt_gatt_get_mtu(c) ((c)->mtu)
#define bt_gatt_is_subscribed(c,...) ((c)->subscribed)
#define bt_conn_set_security(...) 0
#define bt_conn_ref(c) (c)
#define bt_conn_unref(c) ((void)0)
#define bt_le_adv_start(...) 0
#define bt_enable(...) 0
static int bt_gatt_notify(struct bt_conn*c,const struct bt_gatt_attr*a,const void*buf,uint16_t len) {
    assert(len<=c->mtu-3);return c->tx_fail;
}
static ssize_t bt_gatt_attr_read(struct bt_conn*c,const struct bt_gatt_attr*a,
                               void*buf,uint16_t n,uint16_t off,const void*v,size_t size) {
    if(off>size)return -1;
    size_t z=MIN(n,size-off);
    memcpy(buf,(const uint8_t*)v+off,z);return z;
}
static void sys_put_le16(uint16_t v,uint8_t*p){p[0]=v;p[1]=v>>8;}
