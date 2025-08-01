#include <cstdint>
#include <linux/v4l2-mediabus.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <errno.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

#include <linux/videodev2.h>
#include <linux/v4l2-subdev.h>
#include <linux/media.h>
#include <linux/v4l2-mediabus.h>
#include <linux/major.h>

#define CHECK(x) do { if ((x) < 0) { perror(#x); exit(1); } } while(0)

// Helper for ioctl calls
static int xioctl(int fd, int request, void *arg) {
    int r;
    do { r = ioctl(fd, request, arg); } while (r == -1 && errno == EINTR);
    return r;
}

#define CAM_SOURCE "/dev/video0"
#define CAM_SUBDEV "/dev/v4l-subdev0"
#define CAM_MEDIA "/dev/media0"

#define CODEC_SCALAR_SINK "/dev/video20"
#define CODEC_SCALAR_SOURCE "/dev/video21"
#define CODEC_SCALAR_MEDIA "/dev/media3"

#define JPEG_SINK "/dev/video31"
#define JPEG_SOURCE "/dev/video31"
#define JPEG_MEDIA "/dev/media4"


#define CAM_DEVICE "/dev/video0"
#define CAM_SUB_DEVICE "/dev/v4l-subdev0"
#define CODEC_DEVICE "/dev/video21"

#define CAM_MEDIA_DEVICE "/dev/media0"
#define CODEC_MEDIA_DEVICE "/dev/media2"
static const char H264_DEVICE[] = "/dev/video11";
static const char JPEG_DEVICE[] = "/dev/video31";


int open_fds[8] = {-1};
void OpenFdsAdd(int fd){
    for(int i=0;i<sizeof(open_fds)/sizeof(open_fds[0]);i++){
        if(open_fds[i] == -1){
            open_fds[i] = fd;
            return;
        }
    };
    fprintf(stderr,"open_fds array reach max\n");
    exit(-1);
};
void CloseAllFds(){
    for(int i=0;i<sizeof(open_fds)/sizeof(open_fds[0]);i++){
        if(open_fds[i] == -1){
            return;
        }
        close(open_fds[i]);
    };
    return;
};

void InitDevices();
bool V4L2SetRes(int fd,bool capture,uint32_t width,uint32_t height);
bool V4L2SetResMP(int fd,uint8_t num_planes,uint8_t* fmt_bytes,bool capture,uint32_t width,uint32_t height);
bool V4L2SetFormat(int fd,bool capture,uint32_t fourcc);
bool V4L2SetFormatMP(int fd,bool capture,uint32_t fourcc);
bool V4L2RequestBuffers(int fd, int capture, v4l2_memory mem, uint32_t count);
bool V4L2RequestBuffersMP(int fd, int capture, v4l2_memory mem, uint32_t count);
bool V4L2SelectCrop(int fd,bool capture,uint32_t top,uint32_t left,uint32_t width,uint32_t height);
bool V4L2SelectCropMP(int fd,bool capture,uint32_t top,uint32_t left,uint32_t width,uint32_t height);

void* OpenMMapFile(const char* path,int open_flags,size_t length,int mmap_flags,int mmap_prot);

void PrintMD(int fd);
void PrintPad(media_pad_desc* desc);
void PrintLink(media_link_desc* desc);

uint32_t requested_width = 1280,requested_height = 720;
uint32_t work_width = requested_width,work_height = requested_height;

int wow1 = -2;

int main() {
    memset(open_fds,-1,sizeof(open_fds));
    uint32_t real_width = 0,real_height = 0;

    int cam_media_fd = open(CAM_MEDIA, O_RDWR);
    if(cam_media_fd < 0){
        perror(CAM_MEDIA);
        CloseAllFds();
        return -1;
    };
    OpenFdsAdd(cam_media_fd);

    int cam_source_fd = open(CAM_SOURCE, O_RDWR);
    if(cam_source_fd < 0){
        perror(CAM_SOURCE);
        CloseAllFds();
        return -1;
    };
    OpenFdsAdd(cam_source_fd);


    int cam_subdev_fd = open(CAM_SUBDEV, O_RDWR);
    if(cam_subdev_fd < 0){
        perror(CAM_SUBDEV);
        CloseAllFds();
        return -1;
    };
    OpenFdsAdd(cam_subdev_fd);

    int codec_media_fd = open(CODEC_SCALAR_MEDIA, O_RDWR);
    if(codec_media_fd < 0){
        perror(CODEC_SCALAR_MEDIA);
        CloseAllFds();
        return -1;
    };
    OpenFdsAdd(codec_media_fd);

    int codec_sink_fd = open(CODEC_SCALAR_SINK, O_RDWR);
    if(codec_sink_fd < 0){
        perror(CODEC_MEDIA_DEVICE);
        CloseAllFds();
        return -1;
    };
    OpenFdsAdd(codec_sink_fd);

    int codec_source_fd = open(CODEC_SCALAR_SOURCE, O_RDWR);
    if(codec_source_fd < 0){
        perror(CODEC_MEDIA_DEVICE);
        CloseAllFds();
        return -1;
    };
    OpenFdsAdd(codec_source_fd);


    int jpeg_fd = open(JPEG_SOURCE, O_RDWR);
    if(jpeg_fd < 0){
        perror(JPEG_SOURCE);
        CloseAllFds();
        return -1;
    };
    OpenFdsAdd(jpeg_fd);


    struct v4l2_subdev_format fmt;
    memset(&fmt, 0, sizeof(fmt));

    fmt.which = V4L2_SUBDEV_FORMAT_ACTIVE;   // Apply immediately
    fmt.pad = 0;                             // IMX219 only has one pad (pad0)
    fmt.format.width = requested_width;
    fmt.format.height = requested_height;
    fmt.format.code = MEDIA_BUS_FMT_SRGGB10_1X10; // 10-bit Bayer RG (IMX219 native)
    fmt.format.field = V4L2_FIELD_NONE;
    fmt.format.colorspace = V4L2_COLORSPACE_RAW;

    if(xioctl(cam_subdev_fd, VIDIOC_SUBDEV_S_FMT, &fmt) == -1){
        perror("VIDIOC_SUBDEV_S_FMT");
        CloseAllFds();
        return -1;
    };
    if(xioctl(cam_subdev_fd, VIDIOC_SUBDEV_G_FMT, &fmt) == -1){
        perror("VIDIOC_SUBDEV_G_FMT");
        CloseAllFds();
        return -1;
    };

    real_width = fmt.format.width;
    real_height = fmt.format.height;

    if(work_width == 0 || work_height == 0){
        work_width  = real_width;
        work_height = real_height;
    };


    if(V4L2SetFormat(cam_source_fd,true,V4L2_PIX_FMT_SRGGB10) == false){
        CloseAllFds();
        return -1;
    }

    if(V4L2SetFormat(codec_sink_fd,false,V4L2_PIX_FMT_SRGGB10) == false){
        CloseAllFds();
        return -1;
    }

    if(V4L2SetFormat(codec_source_fd,true,V4L2_PIX_FMT_RGB565) == false){
        CloseAllFds();
        return -1;
    }

    if(V4L2SetFormatMP(jpeg_fd,false,V4L2_PIX_FMT_RGB565) == false){
        CloseAllFds();
        return -1;
    }

    if(V4L2SetFormatMP(jpeg_fd,true,V4L2_PIX_FMT_JPEG) == false){
        CloseAllFds();
        return -1;
    }


    if(V4L2SetRes(cam_source_fd,true, real_width, real_height) == false){
        CloseAllFds();
        return -1;
    }

    if(V4L2SetRes(codec_sink_fd,false, real_width, real_height) == false){
        CloseAllFds();
        return -1;
    }

    if(V4L2SetRes(codec_source_fd,true, work_width, work_height) == false){
        CloseAllFds();
        return -1;
    }

    if(V4L2SetResMP(jpeg_fd,1,(uint8_t[]){2},false, work_width, work_height) == false){
        CloseAllFds();
        return -1;
    }

    if(V4L2SetResMP(jpeg_fd,1,(uint8_t[]){3},true, work_width, work_height) == false){
        CloseAllFds();
        return -1;
    }

    if(V4L2SelectCropMP(jpeg_fd,false,0,0,work_width,work_height) == false){
        CloseAllFds();
        return -1;
    }


    if(V4L2RequestBuffers(cam_source_fd,true,V4L2_MEMORY_MMAP,2) == false){
        CloseAllFds();
        return -1;
    };

    if(V4L2RequestBuffers(codec_sink_fd,false,V4L2_MEMORY_DMABUF,6) == false){
        CloseAllFds();
        return -1;
    };


    if(V4L2RequestBuffers(codec_source_fd,true,V4L2_MEMORY_MMAP,6) == false){
        CloseAllFds();
        return -1;
    };

    if(V4L2RequestBuffersMP(jpeg_fd,false,V4L2_MEMORY_DMABUF,2) == false){
        CloseAllFds();
        return -1;
    };

    if(V4L2RequestBuffersMP(jpeg_fd,true,V4L2_MEMORY_MMAP,2) == false){
        CloseAllFds();
        return -1;
    };


    v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    if(xioctl(cam_source_fd,VIDIOC_STREAMON,&type) == -1){
        perror(CAM_SOURCE"::VIDIOC_STREAMON");
        CloseAllFds();
        return -1;
    };

    printf("Starting Stream warming up for 2 seconds\n");
    sleep(2);




    //QUEUEBUFFERS: CAM-SOURCE -> CODEC-SINK
    for (int i = 0; i < 1; i++) {
        v4l2_exportbuffer exp = {0};
        memset(&exp, 0, sizeof(exp));

        exp.type  = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        exp.index = i;

        if(xioctl(cam_source_fd,VIDIOC_EXPBUF,&exp) == -1){
            perror(CAM_SOURCE"::VIDIOC_EXPBUF");
            CloseAllFds();
            return -1;
        };

        v4l2_buffer buffer;

        memset(&buffer, 0, sizeof(buffer));
        buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buffer.memory = V4L2_MEMORY_MMAP;
        buffer.index = i;


        if(xioctl(cam_source_fd,VIDIOC_QBUF,&buffer) == -1){
            perror(CAM_SOURCE"::VIDIOC_QBUF");
            CloseAllFds();
            return -1;
        };

        v4l2_buffer dq_buf = {0};

        memset(&dq_buf,0,sizeof(dq_buf));

        dq_buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        dq_buf.memory = V4L2_MEMORY_MMAP;
        dq_buf.index = 0;


        if(xioctl(cam_source_fd,VIDIOC_DQBUF,&dq_buf) == -1){
            perror(CAM_SOURCE"::VIDIOC_DQBUF");
            CloseAllFds();
            return -1;
        };
        printf("CAM SOURCE DEQUEUED bytesused %u\n",dq_buf.bytesused);



        void *capture_ptr = mmap(NULL, dq_buf.bytesused,
                                 PROT_READ | PROT_WRITE, MAP_SHARED,
                                 cam_source_fd, dq_buf.m.offset);


        FILE *out = fopen("frame.raw.bin", "wb");
        fwrite(capture_ptr, dq_buf.bytesused, 1, out);
        fclose(out);
        type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if(xioctl(codec_source_fd,VIDIOC_STREAMON,&type) == -1){
            perror(CODEC_SCALAR_SOURCE"::VIDIOC_STREAMON");
            CloseAllFds();
            return -1;
        };

        type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
        if(xioctl(codec_sink_fd,VIDIOC_STREAMON,&type) == -1){
            perror(CODEC_SCALAR_SINK"::VIDIOC_STREAMON");
            CloseAllFds();
            return -1;
        };



        for(int j=0;j<6;j++){
            memset(&buffer, 0, sizeof(buffer));
            buffer.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
            buffer.memory = V4L2_MEMORY_DMABUF;
            buffer.m.fd = exp.fd;
            buffer.index = j;

            if(xioctl(codec_sink_fd,VIDIOC_QBUF,&buffer) == -1){
                perror(CODEC_SCALAR_SINK"::VIDIOC_QBUF");
                CloseAllFds();
                return -1;
            };
        }

    }

    //QUEUEBUFFERS: CODEC-SOURCE -> JPEG-SINK -> JPEG-SOURCE


    for (int i = 0; i < 1; i++) {
        v4l2_exportbuffer exp = {0};
        memset(&exp, 0, sizeof(exp));

        exp.type  = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        exp.index = i;

        if(xioctl(codec_source_fd,VIDIOC_EXPBUF,&exp) == -1){
            perror(CODEC_SCALAR_SOURCE"::VIDIOC_EXPBUF");
            CloseAllFds();
            return -1;
        };

        v4l2_buffer buffer;
        v4l2_buffer dq_buf = {0};

        for(int j=0;j<6;j++){

            memset(&buffer, 0, sizeof(buffer));
            buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            buffer.memory = V4L2_MEMORY_MMAP;
            buffer.index = j;

            if(xioctl(codec_source_fd,VIDIOC_QBUF,&buffer) == -1){
                perror(CODEC_SCALAR_SOURCE"::VIDIOC_QBUF");
                CloseAllFds();
                return -1;
            };


            memset(&dq_buf,0,sizeof(dq_buf));

            dq_buf.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
            dq_buf.memory = V4L2_MEMORY_DMABUF;
            dq_buf.index = j;

            if(xioctl(codec_sink_fd,VIDIOC_DQBUF,&dq_buf) == -1){
                perror(CODEC_SCALAR_SINK"::VIDIOC_DQBUF");
                CloseAllFds();
                return -1;
            };
            printf("CODEC SINK DEQUEUED bytesused %u\n",dq_buf.bytesused);





            memset(&dq_buf,0,sizeof(dq_buf));

            dq_buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            dq_buf.memory = V4L2_MEMORY_MMAP;
            dq_buf.index = j;

            if(xioctl(codec_source_fd,VIDIOC_DQBUF,&dq_buf) == -1){
                perror(CODEC_SCALAR_SOURCE"::VIDIOC_DQBUF");
                CloseAllFds();
                return -1;
            };

            printf("CODEC SOURCE DEQUEUED bytesused %u\n",dq_buf.bytesused);




            void *capture_ptr = mmap(NULL, dq_buf.length,
                                     PROT_READ | PROT_WRITE, MAP_SHARED,
                                     codec_source_fd, dq_buf.m.offset);


            FILE* out = fopen("frame.rgb565.bin", "wb");
            fwrite(capture_ptr, dq_buf.bytesused, 1, out);
            fclose(out);
        }




        v4l2_plane planes[VIDEO_MAX_PLANES];
        memset(&planes,0,sizeof(planes));

        memset(&buffer, 0, sizeof(buffer));
        buffer.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
        buffer.memory = V4L2_MEMORY_DMABUF;
        buffer.index = i;
        buffer.length = 1;
        buffer.m.planes = planes;
        planes[0].m.fd = exp.fd;
        planes[0].length = work_width*work_height*2;
        planes[0].bytesused = work_width*work_height*2;

        if(xioctl(jpeg_fd,VIDIOC_QBUF,&buffer) == -1){
            fprintf(stderr,"%u",i);
            perror(JPEG_SINK"::SINK::VIDIOC_QBUF");
            CloseAllFds();
            return -1;
        }

        memset(&buffer, 0, sizeof(buffer));
        memset(&planes,0,sizeof(planes));


        buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        buffer.memory = V4L2_MEMORY_MMAP;
        buffer.index = i;
        buffer.length = 1;
        buffer.m.planes = planes;


        if(xioctl(jpeg_fd,VIDIOC_QBUF,&buffer) == -1){
            perror(JPEG_SOURCE"::SOURCE::VIDIOC_QBUF");
            CloseAllFds();
            return -1;
        };


        type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
        if(xioctl(jpeg_fd,VIDIOC_STREAMON,&type) == -1){
            perror(JPEG_SINK"::SINK::VIDIOC_STREAMON");
            CloseAllFds();
            return -1;
        };

        type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        if(xioctl(jpeg_fd,VIDIOC_STREAMON,&type) == -1){
            perror(JPEG_SINK"::CAPTURE::VIDIOC_STREAMON");
            CloseAllFds();
            return -1;
        };

    v4l2_plane dq_planes[VIDEO_MAX_PLANES];


    memset(dq_planes,0,sizeof(dq_planes));

    memset(&dq_buf,0,sizeof(dq_buf));

    dq_buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    dq_buf.memory = V4L2_MEMORY_DMABUF;
    dq_buf.index = 0;
    dq_buf.length = 1;
    dq_buf.m.planes = dq_planes;


    if(xioctl(jpeg_fd,VIDIOC_DQBUF,&dq_buf) == -1){
        perror(JPEG_SOURCE"::VIDIOC_DQBUF");
        CloseAllFds();
        return -1;
    };
    printf("JPEG SOURCE DEQUEUED\n");

    memset(dq_planes,0,sizeof(dq_planes));
    memset(&dq_buf,0,sizeof(dq_buf));
    dq_buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    dq_buf.memory = V4L2_MEMORY_DMABUF;
    dq_buf.index = 0;
    dq_buf.length = 1;
    dq_buf.m.planes = dq_planes;



    if(xioctl(jpeg_fd, VIDIOC_QUERYBUF, &dq_buf) == -1){
        perror("JPEG::VIDIOC_QUERYBUF");
        CloseAllFds();
        return -1;
    };

    void* capture_ptr = mmap(NULL, dq_buf.m.planes[0].length,
                             PROT_READ | PROT_WRITE, MAP_SHARED,
                             jpeg_fd, dq_buf.m.planes[0].m.mem_offset);


    FILE* out = fopen("frame.jpeg", "wb");
    fwrite(capture_ptr, dq_buf.m.planes[0].bytesused, 1, out);
    fclose(out);

    memset(dq_planes,0,sizeof(dq_planes));

    memset(&dq_buf,0,sizeof(dq_buf));

    dq_buf.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    dq_buf.memory = V4L2_MEMORY_DMABUF;
    dq_buf.index = 0;
    dq_buf.length = 1;
    dq_buf.m.planes = dq_planes;


    if(xioctl(jpeg_fd,VIDIOC_DQBUF,&dq_buf) == -1){
        perror(JPEG_SINK"::VIDIOC_DQBUF");
        CloseAllFds();
        return -1;
    };
    printf("JPEG SINK DEQUEUED\n");

    }











    //PrintMD(codec_media_fd);

    CloseAllFds();
}


void PrintMD(int fd){

    media_device_info md_info = {0};
    memset(&md_info,0,sizeof(md_info));

    if(xioctl(fd,MEDIA_IOC_DEVICE_INFO, &md_info)){
        perror(CAM_MEDIA_DEVICE "::MEDIA_IOC_DEVICE_INFO");

    };

    printf("%s :\n"
           "driver :%s\n"
           "model :%s\n"
           "bus_info :%s\n"
           "MD version :%u\n"
           "HW revision :%u\n"
           "Driver version :%u\n"
           ,
           CAM_MEDIA_DEVICE,md_info.driver,md_info.model,md_info.bus_info
           ,md_info.media_version,md_info.hw_revision,md_info.driver_version);

    printf("MD PAD has index ? : %s\n",(MEDIA_V2_PAD_HAS_INDEX(md_info.media_version))?"TRUE":"FALSE");

    media_v2_topology md_top = {0};
    memset(&md_top,0,sizeof(md_top));

    media_entity_desc ent_desc = {0};
    memset(&ent_desc,0,sizeof(ent_desc));

    ent_desc.id = 0;

    while(true){
        int ret = ioctl(fd, MEDIA_IOC_ENUM_ENTITIES, &ent_desc);
        if(ret == -1 && ent_desc.id != 0){
            break;
        }

        if(ret != -1){
            printf("Found Ent %u:\n",ent_desc.id | (!MEDIA_ENT_ID_FLAG_NEXT));

            printf("Type : %u\n"
                   "Name : %s\n"
                   "Flags : %02X\n"
                   "Pads : #%u\n"
                   "Links (Outbound) : #%u\n"
                   "//////\n"
                   ,
                   ent_desc.type,ent_desc.name,ent_desc.flags,ent_desc.pads,ent_desc.links);

            if(ent_desc.links || ent_desc.pads){
                media_links_enum links = {0};
                memset(&links,0,sizeof(links));

                links.entity = ent_desc.id;

                links.pads = (media_pad_desc*) malloc(sizeof(media_pad_desc) * ent_desc.pads);
                memset(links.pads,0,sizeof(media_pad_desc) * ent_desc.pads);
                links.links = (media_link_desc*) malloc(sizeof(media_link_desc) * ent_desc.links);
                memset(links.links,0,sizeof(media_link_desc) * ent_desc.links);


                if(xioctl(fd, MEDIA_IOC_ENUM_LINKS, &links) == -1){
                    perror(CAM_MEDIA_DEVICE"::MEDIA_IOC_ENUM_LINKS");
                };


                for(int i=0;i<ent_desc.pads;i++){
                    printf("/////PAD%u\n",i);
                    PrintPad(links.pads+i);
                    printf("/////\n");
                };

                for(int i=0;i<ent_desc.links;i++){
                    printf("/////LINK%u\n",i);
                    PrintLink(links.links+i);
                    printf("/////\n");
                };


                free(links.pads);
                free(links.links);



            }

        };
        ent_desc.id = ent_desc.id | MEDIA_ENT_ID_FLAG_NEXT;

    };

};

void PrintPad(media_pad_desc* desc){
    printf("Entity ID: %u\n"
           "IDX : %u\n"
           "Flags : 0x%02X\n",desc->entity,desc->index,desc->flags);

};

void PrintLink(media_link_desc* desc){
    printf("SOURCE Pad ENT|IDX: %u %u\n"
           "SINK Pad ENT|IDX: %u %u\n"
           "Flags : 0x%02X\n",
           desc->source.entity,desc->source.index,
           desc->sink.entity,desc->sink.index,
           desc->flags);
};



void* OpenMMapFile(const char* path,int open_flags,size_t length,int mmap_flags,int mmap_prot){
    const char *fname = path;
    size_t filesize = length; // 16 KB

    // 1️⃣ Open file
    int fd = open(fname, open_flags, 0666);
    if (fd < 0) { perror("OpenMMapFile::open"); return NULL; }

    // 2️⃣ Ensure the file is the right size
    if (ftruncate(fd, filesize) < 0) {
        perror("OpenMMapFile::ftruncate");
        close(fd);
        return NULL; }

    // 3️⃣ Map it into memory
    void *map = mmap(NULL, filesize, mmap_flags, mmap_prot, fd, 0);
    if (map == MAP_FAILED) {
        perror("OpenMMapFile::mmap");
        close(fd);
        return NULL; }

    close(fd); // can close fd, mapping stays valid
    //
    return map;

    /*
    // 4️⃣ Use the mapped region like a normal array
    strcpy((char*)map, "Hello mmap file!");

    // 5️⃣ Optional: flush changes explicitly
    if (msync(map, filesize, MS_SYNC) < 0) { perror("msync"); }

    // 6️⃣ Cleanup
    munmap(map, filesize);
    */
};



static v4l2_format fmt = {0};


bool V4L2SetRes(int fd,bool capture,uint32_t width,uint32_t height){
    memset(&fmt,0,sizeof(fmt));
    fmt.type = (capture)?V4L2_BUF_TYPE_VIDEO_CAPTURE:V4L2_BUF_TYPE_VIDEO_OUTPUT;

    if(xioctl(fd,VIDIOC_G_FMT, &fmt) == -1){
        fprintf(stderr,"V4L2SetRes::VIDIOC_G_FMT::");
        perror((capture)?"CAPTURE":"OUTPUT");
        return false;
    }

    fmt.fmt.pix.width = width;
    fmt.fmt.pix.height = height;

    if(xioctl(fd,VIDIOC_S_FMT, &fmt) == -1){
        fprintf(stderr,"V4L2SetRes::VIDIOC_S_FMT::");
        perror((capture)?"CAPTURE":"OUTPUT");
        return false;
    }


    if(xioctl(fd,VIDIOC_G_FMT, &fmt) == -1){
        fprintf(stderr,"V4L2SetRes::VIDIOC_G_FMT::");
        perror((capture)?"CAPTURE":"OUTPUT");
        return false;
    }

    if(fmt.fmt.pix.width != width || fmt.fmt.pix.height != height){

        printf("WARNING: Requested Width or Height does not equal actual\n"
               "        REQ    |SET   \n"
               "WIDTH : %u     |%u\n"
               "HEIGHT: %u     |%u\n",
               fmt.fmt.pix.width,width,fmt.fmt.pix.height,height);

    }

    return true;
};


bool V4L2SetFormat(int fd,bool capture,uint32_t fourcc){
    memset(&fmt,0,sizeof(fmt));
    fmt.type = (capture)?V4L2_BUF_TYPE_VIDEO_CAPTURE:V4L2_BUF_TYPE_VIDEO_OUTPUT;

    if(xioctl(fd,VIDIOC_G_FMT, &fmt) == -1){
        fprintf(stderr,"V4L2SetFormat::VIDIOC_G_FMT::");
        perror((capture)?"CAPTURE":"OUTPUT");
        return false;
    }

    fmt.fmt.pix.pixelformat = fourcc;

    if(xioctl(fd,VIDIOC_S_FMT, &fmt) == -1){
        fprintf(stderr,"V4L2SetFormat::VIDIOC_S_FMT::");
        perror((capture)?"CAPTURE":"OUTPUT");
        return false;
    }

    if(xioctl(fd,VIDIOC_G_FMT, &fmt) == -1){
        fprintf(stderr,"V4L2SetFormat::VIDIOC_G_FMT::");
        perror((capture)?"CAPTURE":"OUTPUT");
        return false;
    }

    if(fmt.fmt.pix.pixelformat != fourcc){
        uint32_t set_fourcc = fmt.fmt.pix.pixelformat;
        printf("ERROR: Requested %c%c%c%c Got %c%c%c%c\n",
              ((uint8_t*)&fourcc)[0],
              ((uint8_t*)&fourcc)[1],
              ((uint8_t*)&fourcc)[2],
              ((uint8_t*)&fourcc)[3],
              ((uint8_t*)&set_fourcc)[0],
              ((uint8_t*)&set_fourcc)[1],
              ((uint8_t*)&set_fourcc)[2],
              ((uint8_t*)&set_fourcc)[3]
               );
        return false;
    };

    return true;
};

bool V4L2SetFormatMP(int fd,bool capture,uint32_t fourcc){
    memset(&fmt,0,sizeof(fmt));
    fmt.type = (capture)?V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE:V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;

    if(xioctl(fd,VIDIOC_G_FMT, &fmt) == -1){
        fprintf(stderr,"V4L2SetFormat::VIDIOC_G_FMT::");
        perror((capture)?"CAPTURE":"OUTPUT");
        return false;
    }

    fmt.fmt.pix_mp.pixelformat = fourcc;

    if(xioctl(fd,VIDIOC_S_FMT, &fmt) == -1){
        fprintf(stderr,"V4L2SetFormat::VIDIOC_S_FMT::");
        perror((capture)?"CAPTURE":"OUTPUT");
        return false;
    }

    if(xioctl(fd,VIDIOC_G_FMT, &fmt) == -1){
        fprintf(stderr,"V4L2SetFormat::VIDIOC_G_FMT::");
        perror((capture)?"CAPTURE":"OUTPUT");
        return false;
    }

    if(fmt.fmt.pix_mp.pixelformat != fourcc){
        uint32_t set_fourcc = fmt.fmt.pix_mp.pixelformat;
        printf("ERROR: Requested %c%c%c%c Got %c%c%c%c\n",
              ((uint8_t*)&fourcc)[0],
              ((uint8_t*)&fourcc)[1],
              ((uint8_t*)&fourcc)[2],
              ((uint8_t*)&fourcc)[3],
              ((uint8_t*)&set_fourcc)[0],
              ((uint8_t*)&set_fourcc)[1],
              ((uint8_t*)&set_fourcc)[2],
              ((uint8_t*)&set_fourcc)[3]
               );
        return false;
    };

    return true;
};


bool V4L2SetFPS(int fd,bool capture,int fps){
    memset(&fmt,0,sizeof(fmt));
    fmt.type = (capture)?V4L2_BUF_TYPE_VIDEO_CAPTURE:V4L2_BUF_TYPE_VIDEO_OUTPUT;

};


bool V4L2SetResMP(int fd,uint8_t num_planes,uint8_t* fmt_bytes,bool capture,uint32_t width,uint32_t height){
    memset(&fmt,0,sizeof(fmt));
    fmt.type = (capture)?V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE:V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;

    if(xioctl(fd,VIDIOC_G_FMT, &fmt) == -1){
        fprintf(stderr,"V4L2SetResMP::VIDIOC_G_FMT::");
        perror((capture)?"CAPTURE":"OUTPUT");
        return false;
    }

    fmt.fmt.pix_mp.width = width;
    fmt.fmt.pix_mp.height = height;
    fmt.fmt.pix_mp.num_planes = num_planes;
    if(num_planes == 1){
        fmt.fmt.pix_mp.field = V4L2_FIELD_NONE;
        fmt.fmt.pix_mp.plane_fmt[0].bytesperline = width * fmt_bytes[0];
        fmt.fmt.pix_mp.plane_fmt[0].sizeimage = width * height * fmt_bytes[0];
    };

    if(xioctl(fd,VIDIOC_S_FMT, &fmt) == -1){
        fprintf(stderr,"V4L2SetResMP::VIDIOC_S_FMT::");
        perror((capture)?"CAPTURE":"OUTPUT");
        return false;
    }


    if(xioctl(fd,VIDIOC_G_FMT, &fmt) == -1){
        fprintf(stderr,"V4L2SetResMP::VIDIOC_G_FMT::");
        perror((capture)?"CAPTURE":"OUTPUT");
        return false;
    }

    if(fmt.fmt.pix_mp.width != width || fmt.fmt.pix_mp.height != height){

        printf("WARNING: Requested Width or Height does not equal actual\n"
               "        REQ    |SET   \n"
               "WIDTH : %u     |%u\n"
               "HEIGHT: %u     |%u\n",
               fmt.fmt.pix_mp.width
               ,width
               ,fmt.fmt.pix_mp.height
               ,height);

    }

    return true;
};

v4l2_selection sel = {0};

bool V4L2SelectCrop(int fd,bool capture,uint32_t top,uint32_t left,uint32_t width,uint32_t height){
    memset(&sel,0,sizeof(sel));
    sel.type = (capture)?V4L2_BUF_TYPE_VIDEO_CAPTURE:V4L2_BUF_TYPE_VIDEO_OUTPUT;
    sel.target = V4L2_SEL_TGT_CROP;
    sel.r.left = left;
    sel.r.top = top;
    sel.r.width = width;
    sel.r.height = height;
    if(xioctl(fd,VIDIOC_S_SELECTION, &sel) == -1){
        perror("V4l2SelectCrop::VIDIOC_S_SELECTION");
        return false;
    };

};

bool V4L2SelectCropMP(int fd,bool capture,uint32_t top,uint32_t left,uint32_t width,uint32_t height){
    memset(&sel,0,sizeof(sel));

    sel.type = (capture)?V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE:V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    sel.target = V4L2_SEL_TGT_CROP;
    sel.r.left = left;
    sel.r.top = top;
    sel.r.width = width;
    sel.r.height = height;

    if(xioctl(fd,VIDIOC_S_SELECTION, &sel) == -1){
        perror("V4l2SelectCrop::VIDIOC_S_SELECTION");
        return false;
    };
    return true;
};


v4l2_requestbuffers req_buf = {0};

bool V4L2RequestBuffers(int fd, int capture, v4l2_memory mem, uint32_t count){
    memset(&req_buf,0,sizeof(req_buf));
    req_buf.type = (capture)?V4L2_BUF_TYPE_VIDEO_CAPTURE:V4L2_BUF_TYPE_VIDEO_OUTPUT;
    req_buf.memory = mem;
    req_buf.count = count;

    if(xioctl(fd,VIDIOC_REQBUFS, &req_buf) == -1){
        perror("V4L2RequestBuffers::VIDIOC_REQBUFS");
        return false;
    };

    if(req_buf.count != count){
        fprintf(stderr,"ERROR: Returned buffer count does not equal requested %u != %u\n",req_buf.count,count);
        return false;
    };

    return true;
};

bool V4L2RequestBuffersMP(int fd, int capture, v4l2_memory mem, uint32_t count){
    memset(&req_buf,0,sizeof(req_buf));
    req_buf.type = (capture)?V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE:V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    req_buf.memory = mem;
    req_buf.count = count;

    if(xioctl(fd,VIDIOC_REQBUFS, &req_buf) == -1){
        perror("V4L2RequestBuffersMP::VIDIOC_REQBUFS");
        return false;
    };

    if(req_buf.count != count){
        fprintf(stderr,"ERROR: Returned buffer count does not equal requested\n");
        return false;
    };

    return true;
};





