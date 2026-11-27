// SPDX-License-Identifier: BSD-2-Clause-Patent
// Exercise the real table selector with the board's firmware-derived OPPs.
#include "Sm8750SocInfo.h"
#include "erhai/ErhaiGpuInputs.h"
#include <assert.h>
#include <stdio.h>
static const Sm8750GpuLevel levels[][16]={PIANO_GPU_BIN0_LEVELS,PIANO_GPU_BIN1_LEVELS,
    PIANO_GPU_BIN2_LEVELS,PIANO_GPU_BIN3_LEVELS,PIANO_GPU_BIN4_LEVELS,PIANO_GPU_BIN5_LEVELS};
int main(void)
{
    const unsigned counts[]={PIANO_GPU_BIN0_COUNT,PIANO_GPU_BIN1_COUNT,PIANO_GPU_BIN2_COUNT,
        PIANO_GPU_BIN3_COUNT,PIANO_GPU_BIN4_COUNT,PIANO_GPU_BIN5_COUNT};
    const unsigned speed[]=PIANO_GPU_BIN_SPEED, skus[]=PIANO_GPU_BIN_SKU_COUNT, initial[]=PIANO_GPU_BIN_INITIAL;
    const unsigned sku[][4]=PIANO_GPU_BIN_SKU;
    const unsigned soc[]={0,0,0,1,0,3};
    Sm8750GpuBin bins[6]={0};
    for(unsigned i=0;i<6;i++) {
        bins[i].levels=levels[i];bins[i].count=counts[i];bins[i].initial=initial[i];
        bins[i].speed_bin=speed[i];bins[i].sku_count=skus[i];
        bins[i].flags=(skus[i]?Sm8750GpuBinHasSku:0)|((!skus[i]||speed[i])?Sm8750GpuBinHasSpeed:0);
        for(unsigned k=0;k<4;k++)bins[i].sku[k]=sku[i][k];
    }
    for(unsigned i=0;i<6;i++) {
        Sm8750GpuLevelTable table;
        assert(Sm8750GpuLevelsSelect(bins,6,speed[i],soc[i],1,&table)==Sm8750SocInfoOk);
        assert(table.bin==(int)i && table.fused);
        unsigned n=0;
        for(unsigned k=0;k<counts[i];k++) {
            if(k && levels[i][k].khz==levels[i][k-1].khz && levels[i][k].vlvl==levels[i][k-1].vlvl)continue;
            const Sm8750GpuLevel *got=&table.levels[n++],*want=&levels[i][k];
            assert(got->khz==want->khz && got->vlvl==want->vlvl && got->acd==want->acd);
            assert(got->bus==want->bus && got->bus_min==want->bus_min && got->bus_max==want->bus_max);
        }
        assert(n==table.count);
    }
    puts("PASS: six fuse/SKU bins preserve every frequency, voltage, bandwidth and ACD value");
}
