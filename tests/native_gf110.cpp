#include "gtx570/native_gf110.h"
#include "check.h"
#include <map>
static int read_reg(void *c,unsigned r,unsigned *out)
{
    auto &m=*static_cast<std::map<unsigned,unsigned>*>(c);
    auto it=m.find(r);if(it==m.end())return 0;
    *out=it->second;return 1;
}
static int failed_read(void *,unsigned,unsigned *out)
{
    *out=123u;return 0;
}
static int empty_read(void *,unsigned,unsigned *) {return 1;}
static int unstable(void *c,unsigned,unsigned *v){*v=++*static_cast<unsigned*>(c);return 1;}
int main()
{
    std::map<unsigned,unsigned> m;FX_NATIVE_IO io{&m,read_reg};
    unsigned a=0,b=0;
    unsigned count=0;FX_NATIVE_IO changing{&count,unstable};
    CHECK(!fx_native_engines(&changing,&a,&b) && !a && !b);
    CHECK(!fx_native_allowed(0) && !fx_native_allowed(0xe050));
    CHECK(!fx_native_engines(&io,&a,&b) && !a && !b);
    m[FX_GF110_PMC_ENABLE]=0;CHECK(fx_native_engines(&io,&a,&b) && !a && !b);
    m[FX_GF110_PMC_ENABLE]=0x400011c1u;
    CHECK(fx_native_engines(&io,&a,&b) && a==0x400011c1u && b==0x400011c0u);
    m[FX_GF110_PMC_ENABLE]=~0u;CHECK(!fx_native_engines(&io,&a,&b) && !a && !b);
    CHECK(fx_gpio_register(31)==0xe284 && !fx_gpio_register(32));
    m[0xe284]=4u<<28;CHECK(fx_native_gpio(&io,31)==1);
    m[0xe284]=0;CHECK(fx_native_gpio(&io,31)==0);
    m[0xe284]=6u<<28;CHECK(fx_native_gpio(&io,31)==-1);
    m[0xe284]=~0u;CHECK(fx_native_gpio(&io,31)==-1);
    a=42;CHECK(!fx_native_read(&io,0xe284,&a) && a==42);
    FX_NATIVE_IO failure{nullptr,failed_read},empty{nullptr,empty_read};
    CHECK(!fx_native_read(&failure,0xe284,&a) && a==42);
    CHECK(!fx_native_read(&empty,0xe284,&a) && a==42);
    CHECK(!fx_native_read(&io,0,&a) && a==42);
    m[0xe284]=0;CHECK(fx_native_read(&io,0xe284,&a) && a==0);
    m[FX_GF110_FBP_COUNT]=6;m[FX_GF110_FBP_DISABLED]=1u<<3;
    for(unsigned i=0;i<6;++i) if(i!=3)m[FX_GF110_FBPA_BASE+i*4096]=256;
    CHECK(fx_native_vram(&io,&a,&b) && a==1280 && b==5);
    m[FX_GF110_FBPA_BASE]=~0u;CHECK(!fx_native_vram(&io,&a,&b));
    m[FX_GF110_FBP_COUNT]=7;CHECK(!fx_native_vram(&io,&a,&b));
    CHECK(!fx_native_temperature(&io,&a));
    m[FX_GF110_FUSE_GATE]=0x800;m[FX_GF110_FUSE_ACCESS]=1;
    m[FX_GF110_TEMP_FUSE]=1;m[FX_GF110_TEMP_CTRL0]=0x80000000;
    m[FX_GF110_TEMP_CTRL1]=0;m[FX_GF110_TEMP_VALUE]=65;
    CHECK(fx_native_temperature(&io,&a) && a==65);
    m[FX_GF110_TEMP_VALUE]=~0u;CHECK(!fx_native_temperature(&io,&a));
    m[FX_GF110_FAN_CTRL]=1;m[FX_GF110_FAN_PERIOD]=27000000;
    m[FX_GF110_FAN_COUNT]=100;CHECK(fx_native_tach(&io,&a,&b) && a==100 && b==27000000);
    m[FX_GF110_FAN_CTRL]=3;CHECK(!fx_native_tach(&io,&a,&b));
    return 0;
}
