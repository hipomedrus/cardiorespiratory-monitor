/* ENS491 Dual 1.0.0-rc1. Bench and simulator acquisition only. */
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>
#include <stdbool.h>
#include <errno.h>
#include "wire.h"
#include "sensors.h"

enum phase { IDLE, STARTING, RUNNING, STOPPING, DONE, ERROR };
enum fault { OK, ADS_INIT, MAX_INIT, DRDY_TIMEOUT, SPI_IO, STALE_FRAME, BAD_STATUS,
             MAX_IO, PWR_RESET, OVERFLOW, PPG_TIMEOUT, QUEUE_FULL, BLE_DROP,
             LINK_LOST, SHUTDOWN, NOT_SUBSCRIBED, LOW_MTU, SECURITY, SEQ_LIMIT };
enum counter { E_N, P_N, E_TX, P_TX, E_CRC, P_CRC, EDGES, STALE, BAD, QDROP,
    TXDROP, PEAK, IRQ, IRQ_TO, OVF, ALC, RED_CLIP, IR_CLIP, ECG_CLIP,
    MAX_PENDING, MAX_GAP_MS, PRE_PWR, ADS_ID, MAX_ID, R1, R2, RLD, SAFE,
    MARKS, MARK_LO, MARK_HI, ADC_MAX_US, COUNT };
static atomic_t metrics[COUNT], phase, fault, halt, mode, session, pa;
static atomic_t request, linked, locked_out;
static struct bt_conn *peer, *stream;
K_MUTEX_DEFINE(conn_lock);
K_SEM_DEFINE(go,0,1);
K_SEM_DEFINE(optical_go,0,1);
K_SEM_DEFINE(optical_done,0,1);
K_SEM_DEFINE(tx_done,0,1);
K_MSGQ_DEFINE(fifo,sizeof(struct item),768,4);
static uint64_t epoch;
static uint64_t now_us(void) { return k_ticks_to_us_floor64(k_uptime_ticks()); }
static void fail(enum fault code) {
    atomic_cas(&fault,0,code);
    atomic_set(&halt,1);
}
static void peak(int key, uint32_t n) {
    if (n>(uint32_t)atomic_get(&metrics[key])) atomic_set(&metrics[key],n);
}
static bool active(void) {
    int s=atomic_get(&phase);
    return s>=STARTING && s<=STOPPING;
}
static const struct gpio_dt_spec leds[]={
    GPIO_DT_SPEC_GET(DT_ALIAS(led0),gpios),GPIO_DT_SPEC_GET(DT_ALIAS(led1),gpios)};
static const struct gpio_dt_spec keys[]={
    GPIO_DT_SPEC_GET(DT_ALIAS(sw0),gpios),GPIO_DT_SPEC_GET(DT_ALIAS(sw1),gpios)};

#define UUID_N(n) BT_UUID_128_ENCODE(n,0x4912,0x4d31,0x8000,UINT64_C(1))
#define ID_N(n) BT_UUID_DECLARE_128(UUID_N(n))
static ssize_t control(struct bt_conn *,const struct bt_gatt_attr *,const void *,
                       uint16_t,uint16_t,uint8_t);
static ssize_t status_read(struct bt_conn *,const struct bt_gatt_attr *,void *,uint16_t,uint16_t);
static ssize_t stats_read(struct bt_conn *,const struct bt_gatt_attr *,void *,uint16_t,uint16_t);
BT_GATT_SERVICE_DEFINE(dual,
    BT_GATT_PRIMARY_SERVICE(ID_N(0x491d0001)),
    BT_GATT_CHARACTERISTIC(ID_N(0x491d0002),BT_GATT_CHRC_WRITE,
        BT_GATT_PERM_WRITE_ENCRYPT,NULL,control,NULL),
    BT_GATT_CHARACTERISTIC(ID_N(0x491d0003),BT_GATT_CHRC_READ,
        BT_GATT_PERM_READ,status_read,NULL,NULL),
    BT_GATT_CHARACTERISTIC(ID_N(0x491d0004),BT_GATT_CHRC_NOTIFY,
        BT_GATT_PERM_NONE,NULL,NULL,NULL),
    BT_GATT_CCC(NULL,BT_GATT_PERM_READ_ENCRYPT|BT_GATT_PERM_WRITE_ENCRYPT),
    BT_GATT_CHARACTERISTIC(ID_N(0x491d0005),BT_GATT_CHRC_READ,
        BT_GATT_PERM_READ_ENCRYPT,stats_read,NULL,NULL));
#define DATA_ATTR (&dual.attrs[6])
static int readiness(struct bt_conn *c) {
    if (!c || !atomic_get(&linked)) return LINK_LOST;
    if (bt_conn_get_security(c)<BT_SECURITY_L2) return SECURITY;
    if (bt_gatt_get_mtu(c)<100) return LOW_MTU;
    if (!bt_gatt_is_subscribed(c,DATA_ATTR,BT_GATT_CCC_NOTIFY)) return NOT_SUBSCRIBED;
    return OK;
}
static int schedule(struct bt_conn *c,unsigned test,unsigned power) {
    int rc=readiness(c);
    if (rc || atomic_get(&locked_out) || active() || !atomic_cas(&request,0,1))
        return -EBUSY;
    stream=bt_conn_ref(c);
    atomic_set(&mode,test); atomic_set(&pa,power);
    atomic_clear(&halt); atomic_clear(&fault);
    for (int i=0;i<COUNT;i++) atomic_clear(&metrics[i]);
    atomic_inc(&session);
    atomic_set(&phase,STARTING);
    k_sem_give(&go);
    return 0;
}
static ssize_t control(struct bt_conn *c,const struct bt_gatt_attr *attr,const void *data,
                       uint16_t len,uint16_t offset,uint8_t flags) {
    ARG_UNUSED(attr); ARG_UNUSED(flags);
    const uint8_t *p=data;
    if (offset || !len) return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    if (len==1 && p[0]==2) { if (active()) atomic_set(&halt,1); return len; }
    if (len!=3 || p[0]!=1 || p[1]>2 || !p[2] || p[2]>DEFAULT_PA)
        return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
    return schedule(c,p[1],p[2]) ? BT_GATT_ERR(BT_ATT_ERR_UNLIKELY) : len;
}
static ssize_t status_read(struct bt_conn *c,const struct bt_gatt_attr *attr,void *buf,
                           uint16_t len,uint16_t offset) {
    uint8_t v[20]={1,atomic_get(&phase),atomic_get(&mode),atomic_get(&fault)};
    le32(v+4,atomic_get(&session));
    sys_put_le16(bt_gatt_get_mtu(c),v+8);
    v[10]=atomic_get(&pa); v[11]=readiness(c);
    le32(v+12,atomic_get(&metrics[E_N])); le32(v+16,atomic_get(&metrics[P_N]));
    return bt_gatt_attr_read(c,attr,buf,len,offset,v,sizeof(v));
}
static ssize_t stats_read(struct bt_conn *c,const struct bt_gatt_attr *attr,void *buf,
                          uint16_t len,uint16_t offset) {
    /* One client. Keep a stable snapshot for ATT Read Blob. */
    static uint8_t snapshot[4*(COUNT+1)];
    if (!offset) {
        le32(snapshot,atomic_get(&session));
        for (int i=0;i<COUNT;i++) le32(snapshot+4+4*i,atomic_get(&metrics[i]));
    }
    return bt_gatt_attr_read(c,attr,buf,len,offset,snapshot,sizeof(snapshot));
}
static void enqueue(unsigned kind,uint64_t t,const uint8_t *raw) {
    struct item p={0};
    uint32_t seq=(uint32_t)atomic_inc(&metrics[E_N+kind])+1u;
    if (!seq) { fail(SEQ_LIMIT); return; }
    make_item(&p,kind,seq,t,raw);
    uint32_t crc=~(uint32_t)atomic_get(&metrics[E_CRC+kind]);
    atomic_set(&metrics[E_CRC+kind],~wire_crc(crc,p.bytes,width(kind)));
    if (k_msgq_put(&fifo,&p,K_NO_WAIT)) { atomic_inc(&metrics[QDROP]); fail(QUEUE_FULL); }
    else peak(PEAK,k_msgq_num_used_get(&fifo));
}
static void flush(struct batch *b,unsigned kind) {
    if (!b->n) return;
    if (readiness(stream) || bt_gatt_notify(stream,DATA_ATTR,b->buf,HEAD+b->n*width(kind))) {
        atomic_add(&metrics[TXDROP],b->n);
        fail(BLE_DROP);
    } else atomic_add(&metrics[E_TX+kind],b->n);
    b->n=0;
}
static void transmit(void *a,void *b,void *c) {
    ARG_UNUSED(a);ARG_UNUSED(b);ARG_UNUSED(c);
    struct batch batches[2]={0};
    int64_t first[2]={0};
    struct item p;
    for (;;) {
        if (!k_msgq_get(&fifo,&p,K_MSEC(10))) {
            if (p.kind==END) {
                flush(&batches[0],0);flush(&batches[1],1);
                k_sem_give(&tx_done);
                continue;
            }
            struct batch *x=&batches[p.kind];
            if (!x->n) first[p.kind]=k_uptime_get();
            append(x,&p,atomic_get(&session));
            if (x->n>=MIN(capacity(bt_gatt_get_mtu(stream),p.kind),p.kind==ECG?13u:4u))
                flush(x,p.kind);
        }
        for (unsigned i=0;i<2;i++)
            if (batches[i].n && k_uptime_get()-first[i]>=35) flush(&batches[i],i);
    }
}
K_THREAD_DEFINE(tx_worker,3584,transmit,NULL,NULL,NULL,5,0,0);

struct edge { uint64_t t; uint32_t seq; };
K_MSGQ_DEFINE(edges,sizeof(struct edge),4,8);
static struct gpio_callback drdy;
static void on_drdy(const struct device *dev,struct gpio_callback *cb,uint32_t pins) {
    ARG_UNUSED(dev);ARG_UNUSED(cb);ARG_UNUSED(pins);
    struct edge e={now_us(),(uint32_t)atomic_inc(&metrics[EDGES])+1u};
    if (k_msgq_put(&edges,&e,K_NO_WAIT)) {atomic_inc(&metrics[STALE]);fail(STALE_FRAME);}
}
static void optical(void *a,void *b,void *c) {
    ARG_UNUSED(a);ARG_UNUSED(b);ARG_UNUSED(c);
    for (;;) {
        k_sem_take(&optical_go,K_FOREVER);
        int64_t prev=k_uptime_get(),last=prev;
        unsigned warm=WARMUP;
        while (!atomic_get(&halt)) {
            if (k_sem_take(&int_ready,K_MSEC(25))) atomic_inc(&metrics[IRQ_TO]);
            if (atomic_get(&halt)) break;
            uint8_t flags=0, ptr[3];
            if (read_bytes(REG_STATUS1,&flags,1) || read_bytes(REG_FIFO_WR,ptr,3)) {
                fail(MAX_IO);break;
            }
            if (flags&1) {fail(PWR_RESET);break;}
            if (flags&0x20) atomic_inc(&metrics[ALC]);
            int64_t now=k_uptime_get();
            unsigned gap=(unsigned)(now-prev);
            prev=now;peak(MAX_GAP_MS,gap);
            atomic_add(&metrics[OVF],ptr[1]&31);
            if (gap>250 || (ptr[1]&31)) {fail(OVERFLOW);break;}
            unsigned n=(ptr[0]+32u-ptr[2])&31u;
            peak(MAX_PENDING,n);
            if (!n && now-last>300) {fail(PPG_TIMEOUT);break;}
            while (n-- && !atomic_get(&halt)) {
                uint8_t raw[6];
                if (read_bytes(REG_FIFO_DATA,raw,6)) {fail(MAX_IO);break;}
                uint64_t t=now_us()-epoch;
                last=k_uptime_get();
                if (warm) {--warm;continue;}
                if (unpack18(raw)>=NEAR_RAIL) atomic_inc(&metrics[RED_CLIP]);
                if (unpack18(raw+3)>=NEAR_RAIL) atomic_inc(&metrics[IR_CLIP]);
                enqueue(PPG,t,raw);
            }
            atomic_set(&metrics[IRQ],atomic_get(&int_edges));
        }
        k_sem_give(&optical_done);
    }
}
K_THREAD_DEFINE(ppg_worker,3072,optical,NULL,NULL,NULL,2,0,0);

static int configure_ads(bool test) {
    uint8_t id=0;
    if (ads_reset() || ads_command(CMD_SDATAC) || ads_read_reg(0,&id)) return -EIO;
    atomic_set(&metrics[ADS_ID],id);
    if (id!=EXPECTED_ID || set_verified(9,2) || set_verified(1,2) ||
        set_verified(2,test?0xA3:0xA0) || set_verified(4,test?5:1) ||
        set_verified(5,test?5:0) || set_verified(10,3) ||
        set_verified(6,0) || set_verified(7,0)) return -EIO;
    k_msleep(1000);
    if (atomic_get(&halt)) return 0;
    uint8_t rld=test?0:0x2C;
    if (set_verified(6,rld)) return -EIO;
    const uint8_t regs[]={9,10,6}, expected[]={2,3,rld};
    for (unsigned i=0;i<3;i++) {
        uint8_t v;
        if (ads_read_reg(regs[i],&v)) return -EIO;
        atomic_set(&metrics[R1+i],v);
        if (v!=expected[i]) return -EIO;
    }
    k_msleep(1000);
    return 0;
}
static void capture(void) {
    bool started=false,armed=false,ppg=false,clean=true;
    uint8_t id=0;
    int idle=-1;
    unsigned pre=0;
    k_msgq_purge(&edges);
    if (readiness(stream)) {fail(LINK_LOST);goto stop;}
    if (init_sensor() || read_bytes(REG_ID,&id,1) || id!=0x15) {fail(MAX_INIT);goto stop;}
    atomic_set(&metrics[MAX_ID],id);
    if (configure_ads(atomic_get(&mode)==1)) {fail(ADS_INIT);goto stop;}
    if (atomic_get(&halt)) goto stop;
    if (ads_command(CMD_RDATAC)) {fail(SPI_IO);goto stop;}
    if (setup_capture(atomic_get(&pa),true,&idle,&pre)) {fail(MAX_INIT);goto stop;}
    atomic_set(&metrics[PRE_PWR],pre);
    epoch=now_us();
    k_sem_give(&optical_go);ppg=true;
    if (gpio_pin_interrupt_configure(port,PIN_DRDY,GPIO_INT_EDGE_FALLING)) {
        fail(ADS_INIT);goto stop;
    }
    armed=true;
    if (gpio_pin_set_raw(port,PIN_START,1)) {fail(ADS_INIT);goto stop;}
    started=true;
    atomic_set(&phase,RUNNING);
    while (!atomic_get(&halt)) {
        struct edge e;
        if (k_msgq_get(&edges,&e,K_MSEC(100))) {fail(DRDY_TIMEOUT);break;}
        if (atomic_get(&halt)) break;
        uint8_t raw[9];
        if (ads_read_frame(raw)) {fail(SPI_IO);break;}
        uint64_t us=now_us()-e.t;
        peak(ADC_MAX_US,us);
        if (e.seq!=(uint32_t)atomic_get(&metrics[EDGES]) || us>=2000) {
            atomic_inc(&metrics[STALE]);fail(STALE_FRAME);break;
        }
        if ((raw[0]&0xf0)!=0xc0) {atomic_inc(&metrics[BAD]);fail(BAD_STATUS);break;}
        uint32_t ch=(raw[6]<<16)|(raw[7]<<8)|raw[8];
        if (ch>=8220835u && ch<=8556381u) atomic_inc(&metrics[ECG_CLIP]);
        enqueue(ECG,e.t-epoch,raw);
    }
stop:
    atomic_set(&phase,STOPPING);
    atomic_set(&halt,1);
    if (armed && gpio_pin_interrupt_configure(port,PIN_DRDY,GPIO_INT_DISABLE)) clean=false;
    if (gpio_pin_set_raw(port,PIN_START,0)) clean=false;
    if (ppg) k_sem_take(&optical_done,K_FOREVER);
    if (started) k_msleep(30);
    if (started && ads_command(CMD_SDATAC)) clean=false;
    if (gpio_pin_set_raw(port,PIN_RESET,0)) clean=false;
    if (!shutdown_sensor()) clean=false;
    atomic_set(&metrics[SAFE],clean);
    if (!clean) { atomic_set(&locked_out,1);atomic_set(&fault,SHUTDOWN); }
    struct item end={.kind=END};
    k_msgq_put(&fifo,&end,K_FOREVER);
    k_sem_take(&tx_done,K_FOREVER);
    bt_conn_unref(stream); stream=NULL;
    atomic_set(&phase,atomic_get(&fault)?ERROR:DONE);
    atomic_clear(&request);
}
static void acquire(void *a,void *b,void *c) {
    ARG_UNUSED(a);ARG_UNUSED(b);ARG_UNUSED(c);
    for (;;) { k_sem_take(&go,K_FOREVER);capture(); }
}
K_THREAD_DEFINE(ecg_worker,4096,acquire,NULL,NULL,NULL,1,0,0);

static const struct bt_data ad[]={
    BT_DATA_BYTES(BT_DATA_FLAGS,BT_LE_AD_GENERAL|BT_LE_AD_NO_BREDR),
    BT_DATA_BYTES(BT_DATA_UUID128_ALL,UUID_N(0x491d0001))};
static const struct bt_data sd[]={
    BT_DATA(BT_DATA_NAME_COMPLETE,CONFIG_BT_DEVICE_NAME,sizeof(CONFIG_BT_DEVICE_NAME)-1)};
static void advertise(struct k_work *w) {
    ARG_UNUSED(w);
    int rc=bt_le_adv_start(BT_LE_ADV_CONN_FAST_1,ad,ARRAY_SIZE(ad),sd,ARRAY_SIZE(sd));
    if (rc && rc!=-EALREADY) printk("Advertising failed: %d\n",rc);
}
K_WORK_DEFINE(restart,advertise);
static void connected(struct bt_conn *c,uint8_t err) {
    if (err) return;
    k_mutex_lock(&conn_lock,K_FOREVER);
    peer=bt_conn_ref(c);
    atomic_set(&linked,1);
    k_mutex_unlock(&conn_lock);
    int rc=bt_conn_set_security(c,BT_SECURITY_L2);
    if (rc) printk("Encryption request: %d\n",rc);
}
static void disconnected(struct bt_conn *c,uint8_t why) {
    ARG_UNUSED(c);atomic_clear(&linked);
    if (active()) fail(LINK_LOST);
    k_mutex_lock(&conn_lock,K_FOREVER);
    if (peer) bt_conn_unref(peer);
    peer=NULL;
    k_mutex_unlock(&conn_lock);
    printk("HCI disconnect: %02x\n",why);
}
static void recycled(void) { k_work_submit(&restart); }
BT_CONN_CB_DEFINE(callbacks)={.connected=connected,.disconnected=disconnected,.recycled=recycled};
static void press(unsigned i) {
    if (active()) {
        if (!i) atomic_set(&halt,1);
        else if (atomic_get(&phase)==RUNNING) {
            uint64_t t=now_us()-epoch;
            atomic_set(&metrics[MARK_LO],(uint32_t)t);
            atomic_set(&metrics[MARK_HI],(uint32_t)(t>>32));
            atomic_inc(&metrics[MARKS]);
        }
        return;
    }
    if (i) { atomic_set(&mode,atomic_get(&mode)==1?0:1);return; }
    k_mutex_lock(&conn_lock,K_FOREVER);
    if (peer) (void)schedule(peer,atomic_get(&mode)==1?1:0,DEFAULT_PA);
    k_mutex_unlock(&conn_lock);
}
int main(void) {
    for (unsigned i=0;i<2;i++)
        if (!gpio_is_ready_dt(&leds[i]) || !gpio_is_ready_dt(&keys[i]) ||
            gpio_pin_configure_dt(&leds[i],GPIO_OUTPUT_INACTIVE) ||
            gpio_pin_configure_dt(&keys[i],GPIO_INPUT)) return -ENODEV;
    if (ads_gpio_init() || !device_is_ready(bus)) return -ENODEV;
    if (gpio_pin_set_raw(port,PIN_RESET,0)) return -EIO;
    /* Put the optical module in standby even after a DK-only restart. */
    if (init_sensor()) {
        atomic_set(&fault,MAX_INIT);
        atomic_set(&phase,ERROR);
        if (!shutdown_sensor()) {
            atomic_set(&locked_out,1);
            atomic_set(&fault,SHUTDOWN);
        }
    }
    gpio_init_callback(&drdy,on_drdy,BIT(PIN_DRDY));
    if (gpio_add_callback(port,&drdy)) return -EIO;
    atomic_set(&pa,DEFAULT_PA);
    if (bt_enable(NULL)) return -EIO;
    advertise(NULL);
    unsigned held[2]={0};
    for (;;) {
        int64_t ms=k_uptime_get();
        for (unsigned i=0;i<2;i++) {
            if (gpio_pin_get_dt(&keys[i])>0) {
                if (held[i]<4 && ++held[i]==4) press(i);
            } else held[i]=0;
        }
        int s=atomic_get(&phase);
        bool second=s==ERROR ? ms%250<125 :
            (s==STARTING||s==STOPPING) ? ms%500<250 :
            s==RUNNING ? (atomic_get(&mode)==1 ? ms%1000<500 : true) :
            atomic_get(&mode)==1 && ms%1500<100;
        gpio_pin_set_dt(&leds[0],atomic_get(&linked)||ms%1200<120);
        gpio_pin_set_dt(&leds[1],second);
        k_msleep(10);
    }
}
