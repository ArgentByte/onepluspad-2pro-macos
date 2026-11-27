// SPDX-License-Identifier: BSD-2-Clause-Patent
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <pthread.h>
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#else
#include <glob.h>
#endif
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec*1e-9; }
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond=PTHREAD_COND_INITIALIZER;
static unsigned ready; static int go;
static double deadline;
struct worker { uint64_t blocks, checksum; };
static void *work(void *arg) {
    struct worker *w=arg;
    pthread_mutex_lock(&lock); ++ready; pthread_cond_broadcast(&cond);
    while (!go) pthread_cond_wait(&cond,&lock);
    pthread_mutex_unlock(&lock);
    uint64_t x=0x9e3779b97f4a7c15ULL;
    do {
        for (unsigned i=0;i<65536;++i) { x^=x>>12; x^=x<<25; x^=x>>27; x*=2685821657736338717ULL; }
        ++w->blocks;
    } while(now()<deadline);
    w->checksum=x; return NULL;
}
static int cpu(unsigned n,double seconds) {
    pthread_t *threads=calloc(n,sizeof(*threads));
    struct worker *workers=calloc(n,sizeof(*workers));
    if (!threads || !workers) return 1;
    ready=0; go=0;
    for (unsigned i=0;i<n;++i) if (pthread_create(&threads[i],NULL,work,&workers[i])) exit(1);
    pthread_mutex_lock(&lock);
    while (ready<n) pthread_cond_wait(&cond,&lock);
    double start=now(); deadline=start+seconds; go=1; pthread_cond_broadcast(&cond); pthread_mutex_unlock(&lock);
    uint64_t blocks=0, checksum=0;
    for (unsigned i=0;i<n;++i) { pthread_join(threads[i],NULL); blocks+=workers[i].blocks; checksum^=workers[i].checksum; }
    double elapsed=now()-start;
    printf("threads=%u seconds=%.6f score_Miterations_s=%.6f checksum=%016llx\n",n,elapsed,blocks*65536.0/elapsed/1e6,(unsigned long long)checksum);
    free(threads); free(workers); return 0;
}
#ifdef __APPLE__
static int property(const char *service,const char *key,uint64_t *value) {
    io_service_t s=IOServiceGetMatchingService(kIOMainPortDefault,IOServiceMatching(service));
    if (!s) return 1;
    CFStringRef k=CFStringCreateWithCString(NULL,key,kCFStringEncodingUTF8);
    CFTypeRef p=IORegistryEntryCreateCFProperty(s,k,NULL,0);
    int ok=p && CFGetTypeID(p)==CFNumberGetTypeID() && CFNumberGetValue(p,kCFNumberSInt64Type,value);
    if (p) CFRelease(p); CFRelease(k); IOObjectRelease(s); return !ok;
}
#endif
static int frequency(void) {
#ifdef __APPLE__
    int error=0;
    for (unsigned i=0;i<2;++i) {
        char key[48]; uint64_t khz;
        snprintf(key,sizeof(key),"cpu%u-current-khz",i);
        if (property("PianoThermal",key,&khz)) { fprintf(stderr,"%s unavailable\n",key); error=1; }
        else printf("domain=%u scmi_khz=%llu\n",i,(unsigned long long)khz);
    }
    return error;
#else
    glob_t paths={0}; int error=glob("/sys/devices/system/cpu/cpufreq/policy*/scaling_cur_freq",0,NULL,&paths);
    for (size_t i=0;!error && i<paths.gl_pathc;++i) {
        FILE *f=fopen(paths.gl_pathv[i],"r"); unsigned long khz;
        if (!f) { error=1; break; }
        if (fscanf(f,"%lu",&khz)==1) printf("%s=%lu kHz\n",paths.gl_pathv[i],khz); else error=1;
        fclose(f);
    }
    globfree(&paths); return !!error;
#endif
}
static int frames(double seconds) {
#ifdef __APPLE__
    uint64_t first,last;
    if (property("NativeGopDisplay","frames-shown",&first)) { fprintf(stderr,"NativeGopDisplay frames-shown unavailable; integrate the counter patch\n"); return 1; }
    double start=now(); struct timespec delay={(time_t)seconds,(long)((seconds-(time_t)seconds)*1e9)};
    while (nanosleep(&delay,&delay) && errno==EINTR) {}
    if (property("NativeGopDisplay","frames-shown",&last) || last<first) return 1;
    printf("shown=%llu elapsed=%.6f driver_fps=%.3f\n",(unsigned long long)(last-first),now()-start,(last-first)/(now()-start));
    return 0;
#else
    (void)seconds;
    puts("DRM scan timing: sudo trace-cmd record -e drm:drm_vblank_event -e drm:drm_vblank_event_delivered sleep 10");
    puts("sudo trace-cmd report; group by CRTC and count distinct vblank sequences. Vblank is refresh cadence, NOT new-frame FPS.");
    puts("For new-frame FPS, count drm_vblank_event_delivered for the compositor CRTC over the same interaction interval; verify compositor page-flip events are enabled.");
    return 0;
#endif
}
int main(int argc,char **argv) {
    if (argc==2 && !strcmp(argv[1],"freq")) return frequency();
    if (argc>=2 && !strcmp(argv[1],"frames")) {
        char *end; double seconds=argc>2?strtod(argv[2],&end):10;
        if (!(seconds>0 && seconds<=3600) || (argc>2 && *end)) return 2;
        return frames(seconds);
    }
    if (argc>=2 && !strcmp(argv[1],"cpu")) {
        char *end; double seconds=argc>2?strtod(argv[2],&end):5;
        if (!(seconds>0 && seconds<=3600) || (argc>2 && *end)) return 2;
        long n=argc>3?strtol(argv[3],&end,10):sysconf(_SC_NPROCESSORS_ONLN);
        if (n<1 || n>1024 || (argc>3 && *end)) return 2;
        if (cpu(1,seconds)) return 1;
        return cpu((unsigned)n,seconds);
    }
    fprintf(stderr,"Usage: %s cpu [seconds=5] [threads=online] | freq | frames [seconds=10]\n",argv[0]); return 2;
}
