#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <time.h>
#include <wayland-client.h>
#include <libavcodec/avcodec.h>
#include <math.h>
#include <lz4.h>
#include <libavutil/imgutils.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
#include "layer.h"
#include "viewporter.h"

// Un solo decodificador para las dos salidas. Solo se actualizan las superficies visibles.
enum { W=1920, H=1080, F=W*H*4, NBUF=3, MAX_OUT=8 };
static struct wl_compositor *comp;
static struct wl_shm *shm;
static struct zwlr_layer_shell_v1 *shell;
static struct wp_viewporter *vp;
static struct wl_shm_pool *pool;
static struct output {
    struct wl_output *out;
    struct wl_surface *surf;
    struct zwlr_layer_surface_v1 *layer;
    struct wp_viewport *viewport;
    struct wl_callback *cb;
    struct wl_buffer *buf[NBUF];
    int configured, busy[NBUF];
} outputs[MAX_OUT];
static int count;

static void failed(const char *msg) { fprintf(stderr,"%s\n",msg); exit(1); }
static void ready(void *data, struct wl_callback *cb, uint32_t time) {
    ((struct output *)data)->cb=NULL;
    wl_callback_destroy(cb);
}
static const struct wl_callback_listener callback_listener={ready};
static void release(void *data, struct wl_buffer *b) { *(int*)data=0; }
static const struct wl_buffer_listener buf_listener={release};
static void configure(void *data, struct zwlr_layer_surface_v1 *layer,
                      uint32_t serial, uint32_t w, uint32_t h) {
    struct output *o=data;
    zwlr_layer_surface_v1_ack_configure(layer,serial);
    if (!w || !h) return;
    double scale=fmax((double)w/W,(double)h/H);
    double sw=w/scale, sh=h/scale;
    wp_viewport_set_source(o->viewport,wl_fixed_from_double((W-sw)/2),wl_fixed_from_double((H-sh)/2),
                           wl_fixed_from_double(sw),wl_fixed_from_double(sh));
    wp_viewport_set_destination(o->viewport,w,h);
    o->configured=1;
}
static void closed(void *data, struct zwlr_layer_surface_v1 *layer) {
    struct output *o=data;
    o->configured=0;
    if(o->cb) wl_callback_destroy(o->cb);
    o->cb=NULL;
    wp_viewport_destroy(o->viewport);
    zwlr_layer_surface_v1_destroy(layer);
    wl_surface_destroy(o->surf);
    o->surf=NULL;
}
static const struct zwlr_layer_surface_v1_listener layer_listener={configure,closed};

static void setup(struct output *o) {
    o->surf=wl_compositor_create_surface(comp);
    o->viewport=wp_viewporter_get_viewport(vp,o->surf);
    o->layer=zwlr_layer_shell_v1_get_layer_surface(shell,o->surf,o->out,0,"blasphemous-ascii");
    zwlr_layer_surface_v1_add_listener(o->layer,&layer_listener,o);
    zwlr_layer_surface_v1_set_size(o->layer,0,0);
    zwlr_layer_surface_v1_set_anchor(o->layer,15);
    zwlr_layer_surface_v1_set_exclusive_zone(o->layer,-1);
    struct wl_region *empty=wl_compositor_create_region(comp);
    wl_surface_set_input_region(o->surf,empty);
    wl_region_destroy(empty);
    for(int k=0;k<NBUF;++k) {
        o->buf[k]=wl_shm_pool_create_buffer(pool,k*F,W,H,4*W,WL_SHM_FORMAT_XRGB8888);
        wl_buffer_add_listener(o->buf[k],&buf_listener,&o->busy[k]);
    }
    wl_surface_commit(o->surf);
}
static void global(void *data, struct wl_registry *reg, uint32_t name, const char *iface, uint32_t version) {
    if(!strcmp(iface,"wl_compositor")) comp=wl_registry_bind(reg,name,&wl_compositor_interface,1);
    if(!strcmp(iface,"wl_shm")) shm=wl_registry_bind(reg,name,&wl_shm_interface,1);
    if(!strcmp(iface,"zwlr_layer_shell_v1")) shell=wl_registry_bind(reg,name,&zwlr_layer_shell_v1_interface,1);
    if(!strcmp(iface,"wp_viewporter")) vp=wl_registry_bind(reg,name,&wp_viewporter_interface,1);
    if(!strcmp(iface,"wl_output") && count<MAX_OUT) {
        struct output *o=&outputs[count++];
        o->out=wl_registry_bind(reg,name,&wl_output_interface,1);
        if(pool) setup(o);
    }
}
static void removed(void *d,struct wl_registry *r,uint32_t n){}
static const struct wl_registry_listener registry_listener={global,removed};

static AVFormatContext *fmt;
static AVCodecContext *codec;
static AVPacket *pkt;
static AVFrame *frame;
static SwsContext *convert;
static void open_movie(const char *path) {
    if(avformat_open_input(&fmt,path,NULL,NULL)<0 || avformat_find_stream_info(fmt,NULL)<0)
        failed("No se puede abrir el MP4.");
    const AVCodec *decoder=avcodec_find_decoder(AV_CODEC_ID_H264);
    codec=avcodec_alloc_context3(decoder);
    if(!codec || avcodec_parameters_to_context(codec,fmt->streams[0]->codecpar)<0 ||
        codec->width!=W || codec->height!=H) failed("Se esperaba el MP4 de 1920x1080.");
    codec->thread_count=2;
    if(avcodec_open2(codec,decoder,NULL)<0) failed("Error de H.264.");
    pkt=av_packet_alloc();
    frame=av_frame_alloc();
    convert=sws_getContext(W,H,AV_PIX_FMT_YUV420P,W,H,AV_PIX_FMT_BGR0,SWS_FAST_BILINEAR,NULL,NULL,NULL);
    const int *cs=sws_getCoefficients(SWS_CS_ITU709);
    if(!convert || sws_setColorspaceDetails(convert,cs,0,cs,1,0,65536,65536)<0)
        failed("Error en la conversión BT.709.");
}
static void read_frame(void) {
    for(;;) {
        int ret=avcodec_receive_frame(codec,frame);
        if(!ret) break;
        if(ret==AVERROR_EOF) {
            if(av_seek_frame(fmt,0,0,AVSEEK_FLAG_BACKWARD)<0) failed("Error al repetir.");
            avcodec_flush_buffers(codec);
        } else if(ret==AVERROR(EAGAIN)) {
            int end=av_read_frame(fmt,pkt);
            if(end<0 && end!=AVERROR_EOF) failed("Error de lectura.");
            if(end==AVERROR_EOF || !pkt->stream_index) {
                if(avcodec_send_packet(codec,end<0?NULL:pkt)<0) failed("Paquete no válido.");
            }
            av_packet_unref(pkt);
        } else failed("Error de decodificación.");
    }
    if(frame->format!=AV_PIX_FMT_YUV420P || frame->width!=W || frame->height!=H) failed("Formato incorrecto.");
}
// El primer ciclo se decodifica directamente. En los siguientes se recuperan
// los cambios sin pérdida sobre los planos YUV, antes de convertir a RGB.
enum { SIZE=W*H*3/2, FRAMES=240 };
static unsigned char last[SIZE] __attribute__((aligned(64)));
static unsigned char delta[SIZE] __attribute__((aligned(64)));
static void decode(uint8_t *dest) {
    static int index=0, cached=0;
    static char *diffs[FRAMES];
    static int lengths[FRAMES];
    if(!index) memset(last,0,SIZE);
    if(!cached) {
        read_frame();
        if(av_image_copy_to_buffer(delta,SIZE,(const uint8_t *const*)frame->data,frame->linesize,
                                  AV_PIX_FMT_YUV420P,W,H,1)!=SIZE) failed("Error de planos YUV.");
        av_frame_unref(frame);
        for(int i=0;i<SIZE;i++) delta[i]^=last[i];
        int limit=LZ4_compressBound(SIZE);
        char *tmp=malloc(limit);
        if(!tmp) failed("Memoria insuficiente.");
        int n=LZ4_compress_default((const char*)delta,tmp,SIZE,limit);
        if(!n) failed("Error al guardar el fotograma.");
        lengths[index]=n;
        diffs[index]=realloc(tmp,n);
        if(!diffs[index]) failed("Memoria insuficiente.");
    } else if(LZ4_decompress_safe(diffs[index],(char*)delta,lengths[index],SIZE)!=SIZE)
        failed("Error de caché.");
    for(int i=0;i<SIZE;i++) last[i]^=delta[i];
    const uint8_t *src[4]={last,last+W*H,last+W*H*5/4,NULL};
    int pitch[4]={W,W/2,W/2,0};
    uint8_t *dst[4]={dest};
    int strides[4]={W*4};
    sws_scale(convert,src,pitch,0,H,dst,strides);
    if(++index==FRAMES) {
        index=0;
        if(!cached) {
            av_frame_free(&frame);
            av_packet_free(&pkt);
            avcodec_free_context(&codec);
            avformat_close_input(&fmt);
            cached=1;
        }
    }
}
static int64_t now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return ts.tv_sec*1000000000LL+ts.tv_nsec;
}
int main(int argc,char **argv) {
    if(argc<2) return 1;
    open_movie(argv[1]);
    if(argc==3 && !strcmp(argv[2],"--test")) {
        uint8_t *d=malloc(F), *first=malloc(F);
        decode(first);
        for(int k=1;k<=240;k++) decode(d);
        int64_t start=now();
        for(int k=1;k<=240;k++) decode(d);
        printf("Tiempo de cálculo en caché: %.3f s por ciclo.\n",(now()-start)*1e-9);
        if(memcmp(first,d,F)) failed("El bucle no coincide.");
        puts("240 fotogramas y retorno al primero verificados.");
        return 0;
    }
    struct wl_display *display=wl_display_connect(NULL);
    if(!display) failed("Wayland no disponible.");
    struct wl_registry *reg=wl_display_get_registry(display);
    wl_registry_add_listener(reg,&registry_listener,NULL);
    wl_display_roundtrip(display);
    if(!comp || !shm || !shell || !vp || !count) failed("No se detectó la capa de fondo de Wayland.");
    int fd=memfd_create("ascii",MFD_CLOEXEC);
    if(fd<0 || ftruncate(fd,F*NBUF)<0) failed("Error al reservar memoria.");
    uint8_t *map=mmap(NULL,F*NBUF,PROT_WRITE|PROT_READ,MAP_SHARED,fd,0);
    if(map==MAP_FAILED) failed("No hay memoria.");
    pool=wl_shm_create_pool(shm,fd,F*NBUF);
    close(fd);
    for(int i=0;i<count;i++) setup(&outputs[i]);
    int64_t next=now();
    for(;;) {
        int visible=0, free_index=-1;
        for(int i=0;i<count;i++) visible |= outputs[i].configured && !outputs[i].cb;
        for(int k=0;k<NBUF;k++) {
            int busy=0;
            for(int i=0;i<count;i++) busy |= outputs[i].busy[k];
            if(!busy) {free_index=k; break;}
        }
        if(!visible || free_index<0) {
            if(wl_display_dispatch(display)<0) break;
            continue;
        }
        int k=free_index;
        decode(map+k*F);
        if(next>now()) {
            struct timespec ts={next/1000000000,next%1000000000};
            clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&ts,NULL);
        } else if(now()-next>33333333) next=now();
        next+=33333333;
        if (count>1 && wl_display_roundtrip(display)<0) break;
        for(int i=0;i<count;i++) {
            struct output *o=&outputs[i];
            if(!o->configured || o->cb) continue;
            o->busy[k]=1;
            wl_surface_attach(o->surf,o->buf[k],0,0);
            wl_surface_damage(o->surf,0,0,INT32_MAX,INT32_MAX);
            o->cb=wl_surface_frame(o->surf);
            wl_callback_add_listener(o->cb,&callback_listener,o);
            wl_surface_commit(o->surf);
        }
        wl_display_flush(display);
    }
    return 0;
}
