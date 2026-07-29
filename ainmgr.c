#include "ainmgr.h"
#ifdef _WIN32
/* Stub - SPI/AI not available on Windows */
int open_adc(void) { return -1; }
#else
#include <sys/ioctl.h>
#include <fcntl.h>
#include <pthread.h>
#include <unistd.h>

static int   fd_adc;

static unsigned int SPI1_mode;
static unsigned char SPI1_bits = 8;
static unsigned int  SPI1_speed = 1000000;
static unsigned short SPI1_delay=0;

static const int AI_CH_CNT = 8;

int  AIFiltvalue[8][10]={0};

unsigned short PT100_value[20];

//-40-85的PT100电阻值表，5度一个参数，放大100倍
const unsigned short PT100_table[26]={
	8427, 8625, 8822, 9019, 9216,
	9412, 9609, 9804, 10000,10195,
	10390,10585,10779,10937,11167,
	11361,11554,11747,11940,12132,
	12324,12516,12707,12898,13089,
	13280
};

//查表获得温度值，温度范围-40~85，放大10倍
short GetTempValue(unsigned short value) 
{
	unsigned short i=0;
	unsigned short no=0;
	unsigned short retvalue=0;
	float ftmp=0;

    if(value<=PT100_table[0]) return -400;
    else if(value>=PT100_table[25]) return 850;

	for(i=1;i<26;i++)
	{
        if(value<=PT100_table[i]) break;
	}

    ftmp=value-PT100_table[i-1];
    retvalue=PT100_table[i]-PT100_table[i-1];
	ftmp=ftmp/retvalue*50;
	ftmp=-400+50*(i-1)+ftmp;
	retvalue=(short)ftmp;
	return retvalue;
}

static void transfer(int fd, uint8_t const *tx, uint8_t const *rx, size_t len)
{
	int ret;
	struct spi_ioc_transfer tr = {
		.tx_buf = (unsigned long)tx,
		.rx_buf = (unsigned long)rx,
		.len = len,
		.delay_usecs = SPI1_delay,
		.speed_hz = SPI1_speed,
		.bits_per_word = SPI1_bits,
	};
	if (SPI1_mode & SPI_TX_QUAD)
		tr.tx_nbits = 4;
	else if (SPI1_mode & SPI_TX_DUAL)
		tr.tx_nbits = 2;
	if (SPI1_mode & SPI_RX_QUAD)
		tr.rx_nbits = 4;
	else if (SPI1_mode & SPI_RX_DUAL)
		tr.rx_nbits = 2;
	/*if (!(mode & SPI_LOOP)) {
		if (mode & (SPI_TX_QUAD | SPI_TX_DUAL))
			tr.rx_buf = 0;
		else if (mode & (SPI_RX_QUAD | SPI_RX_DUAL))
			tr.tx_buf = 0;
	}*/

	ret = ioctl(fd, SPI_IOC_MESSAGE(1), &tr);
	if (ret < 1) printf("can't send spi message\n");
}

int open_adc()
{
    int ret=0;

    fd_adc = open("/dev/spidev1.0", O_RDWR);
    if (fd_adc == -1)
	{
		printf("Open /dev/adc error\n");
		return -1;
	}

    //mode=SPI_MODE_0 | SPI_TX_DUAL | SPI_RX_DUAL;
	SPI1_mode=SPI_MODE_0;

    ret = ioctl(fd_adc, SPI_IOC_WR_MODE, &SPI1_mode);
	if (ret == -1) 		printf("can't set spi mode\n");
	//ret = ioctl(fd_ADC, SPI_IOC_RD_MODE, &mode);
	//if (ret == -1)		printf("can't get spi mode\n");

    ret = ioctl(fd_adc, SPI_IOC_WR_BITS_PER_WORD, &SPI1_bits);
	if (ret == -1)		printf("can't set bits per word\n");
	//ret = ioctl(fd, SPI_IOC_RD_BITS_PER_WORD, &bits);
	//if (ret == -1)		printf("can't get bits per word\n");

    ret = ioctl(fd_adc, SPI_IOC_WR_MAX_SPEED_HZ, &SPI1_speed);
	if (ret == -1)		printf("can't set max speed hz\n");
	//ret = ioctl(fd, SPI_IOC_RD_MAX_SPEED_HZ, &speed);
	//if (ret == -1)		printf("can't get max speed hz\n");

	return 0;
}

unsigned short read_spi_ad_value(unsigned char ch)
{
	unsigned char rxbuf[10]={0};
    unsigned char txbuf[10];
	unsigned short stmp=0;

    txbuf[0]=ch<<3;
	txbuf[1]=0x00;

    transfer(fd_adc, txbuf, rxbuf, 2);
    transfer(fd_adc, txbuf, rxbuf, 2);

	stmp=(((unsigned short)(rxbuf[0]))<<8)+rxbuf[1];
	return stmp;
}


void * AIthread(void *lp)
{
    int  ret,i,k;
    int  AIvalue[8];
    int  AIvalue_tmp[8];
	int stmp=0;
    int UpperLimit, LowerLimit;
	float f_value;
	int ptr=0;
	int wd_ptr=0;
	int AIsum=0;
	int AImax,AImin;
	unsigned char FaultTimes_DX[8]; //断线检测次数
	unsigned char FaultTimes_DL[8];	//短路检测次数
    int I_tmp=0;
	//pthread_detach(pthread_self());

    ret = open_adc();
    if(ret)
        pthread_exit(NULL);

    for(i=0;i<8;i++)
    {
        AIvalue[i]=0;
        AIvalue_tmp[i]=0;
    }

	printf ("AI thread!\n");
	while(1)
	{
        for(i=0;i<7;i++)
        {
            stmp = read_spi_ad_value(i+1);
            AIFiltvalue[i][ptr] = ((float)stmp)*1000*5/4.096/200;
        }
        ptr++;
        if(ptr>=5)
            ptr=0;

        for(i=0;i<7;i++)
        {
            AIsum=0;
            AImax=AIFiltvalue[i][0];
            AImin=AIFiltvalue[i][0];
            for(k=0;k<5;k++)
            {
                AIsum=AIsum+AIFiltvalue[i][k];
                if(AImax<AIFiltvalue[i][k])
                    AImax=AIFiltvalue[i][k];
                if(AImin>AIFiltvalue[i][k])
                    AImin=AIFiltvalue[i][k];
            }
            AIsum=AIsum-AImax-AImin;
            AIvalue_tmp[i]=AIsum/3;
        }
        AIvalue[0]=AIvalue_tmp[4];
        AIvalue[1]=AIvalue_tmp[5];
        AIvalue[2]=AIvalue_tmp[6];
        AIvalue[3]=AIvalue_tmp[0];
        AIvalue[4]=AIvalue_tmp[3];
        AIvalue[5]=AIvalue_tmp[1];
        AIvalue[6]=AIvalue_tmp[2];

        if(AIvalue[6]>1000)
        {   //大于1000代表接了PT1000
            PT100_value[wd_ptr]=(((float)(AIvalue[5]-AIvalue[6]))/AIvalue[6])*12000;
            AIsum=PT100_value[0]+PT100_value[1]+PT100_value[2]+PT100_value[3]+PT100_value[4];
            AIsum=AIsum/5;
        }
        else
        {   //表示没有接PT1000

        }
        wd_ptr++;
        if(wd_ptr>=20)
            wd_ptr=0;

        for(i=0;i<5;i++)
        {
            if((AIvalue[i]>=4000)&&(AIvalue[i]<=20000))
            {
                f_value=(float)AIvalue[i];
                if(UpperLimit>LowerLimit)
                {
                    f_value=(f_value-4000)/16000*(UpperLimit-LowerLimit)+LowerLimit;
                    I_tmp=(int)(f_value*100);
                }
                FaultTimes_DX[i]=0;
                FaultTimes_DL[i]=0;
            }
            else if(AIvalue[0]<3000)
            {   //断线
                FaultTimes_DX[i]++;
                if(FaultTimes_DX[i]>20)
                {
                    FaultTimes_DX[i]=20;
                }
            }
            else if(AIvalue[0]>21000)
            {//短路
                FaultTimes_DL[i]++;
                if(FaultTimes_DL[i]>20)
                {
                    FaultTimes_DL[i]=20;
                }
            }
		}
        usleep(20000);
	}
}
#endif
