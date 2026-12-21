/* Included after the application translation unit by test_host.py. */
#undef main
int main(void) {
    struct bt_conn c={247,2,1,0};
    connected(&c,0);
    assert(readiness(&c)==OK);
    c.mtu=23; assert(readiness(&c)==LOW_MTU); c.mtu=247;
    c.security=1;assert(readiness(&c)==SECURITY); c.security=2;
    c.subscribed=0;assert(readiness(&c)==NOT_SUBSCRIBED); c.subscribed=1;
    uint8_t cmd[]={1,0,26};
    assert(control(&c,NULL,cmd,3,0,0)<0);
    cmd[2]=25;
    assert(control(&c,NULL,cmd,3,0,0)==3 && phase==STARTING);
    assert(control(&c,NULL,cmd,3,0,0)<0);
    assert(init_sensor()==0 && max_regs[9]==0x83);
    assert(configure_ads(false)==0);
    assert(ads_regs[1]==2 && ads_regs[4]==1 && ads_regs[5]==0 &&
           ads_regs[6]==44 && ads_regs[9]==2 && ads_regs[10]==3);
    assert(configure_ads(true)==0 && ads_regs[2]==0xa3 && ads_regs[5]==5 && ads_regs[6]==0);
    int idle=-1;unsigned pre=0;
    assert(!setup_capture(25,true,&idle,&pre));
    assert(max_regs[9]==3 && max_regs[10]==0x27 && max_regs[12]==25 && max_regs[13]==25);
    assert(shutdown_sensor() && max_regs[9]==0x83 && !max_regs[12] && !max_regs[13]);
    uint8_t status[20],data[132];
    assert(status_read(&c,NULL,status,20,0)==20 && status[0]==1 && status[1]==1);
    assert(stats_read(&c,NULL,data,sizeof(data),0)==132);
    phase=RUNNING;
    press(1);assert(metrics[MARKS]==1);
    press(0);assert(halt==1);
    struct item p;
    uint8_t sample[9]={0xc0};
    enqueue(ECG,10,sample);
    assert(k_msgq_get(&fifo,&p,0)==0 && p.seq==1);
    struct batch b={0};
    append(&b,&p,1);flush(&b,ECG);assert(metrics[E_TX]==1);
    c.tx_fail=-1;append(&b,&p,1);flush(&b,ECG);
    assert(fault==BLE_DROP && metrics[TXDROP]==1);
    fault=halt=0;disconnected(&c,8);
    assert(fault==LINK_LOST && halt && !linked);
    max_regs[255]=0; assert(init_sensor()!=0);
    ads_regs[0]=0; assert(configure_ads(false)!=0);
    return 0;
}
