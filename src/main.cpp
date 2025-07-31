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

#define CHECK(x) do { if ((x) < 0) { perror(#x); exit(1); } } while(0)

#define WIDTH   1280
#define HEIGHT   720
#define BUFFER_COUNT 4

// Helper for ioctl calls
static int xioctl(int fd, int request, void *arg) {
    int r;
    do { r = ioctl(fd, request, arg); } while (r == -1 && errno == EINTR);
    return r;
}

static const char CAM_DEVICE[]  = "/dev/video0";
static const char CAM_CAPTURE_DEVICE[]  = "/dev/video21";
static const char CAM_SUB_DEVICE[]  = "/dev/v4l-subdev0";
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
bool V4L2RequestBuffers(int fd, int capture, v4l2_memory mem, uint32_t count);
bool V4L2RequestBuffersMP(int fd, int capture, v4l2_memory mem, uint32_t count);
bool V4L2SelectCrop(int fd,bool capture,uint32_t top,uint32_t left,uint32_t width,uint32_t height);
bool V4L2SelectCropMP(int fd,bool capture,uint32_t top,uint32_t left,uint32_t width,uint32_t height);

void* OpenMMapFile(const char* path,int open_flags,size_t length,int mmap_flags,int mmap_prot);

uint32_t requested_width = 1280,requested_height = 720;
uint32_t work_width = requested_width,work_height = requested_height;

int main() {


    memset(open_fds,-1,sizeof(open_fds));

    v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    uint32_t real_width = 0,real_height = 0;

    int cam_fd = open(CAM_DEVICE, O_RDWR);
    if(cam_fd < 0){
        perror(CAM_DEVICE);
        CloseAllFds();
        return -1;
    };
    OpenFdsAdd(cam_fd);

    int cam_capture_fd = open(CAM_CAPTURE_DEVICE, O_RDWR);
    if(cam_capture_fd < 0){
        perror(CAM_CAPTURE_DEVICE);
        CloseAllFds();
        return -1;
    };
    OpenFdsAdd(cam_capture_fd);

    int subdev_fd = open(CAM_SUB_DEVICE, O_RDWR);
    if(subdev_fd < 0){
        perror(CAM_SUB_DEVICE);
        CloseAllFds();
        return -1;
    };
    OpenFdsAdd(subdev_fd);

    int jpeg_fd = open(JPEG_DEVICE, O_RDWR);
    if(jpeg_fd < 0){
        perror(JPEG_DEVICE);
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

    if(xioctl(subdev_fd, VIDIOC_SUBDEV_S_FMT, &fmt) == -1){
        perror("VIDIOC_SUBDEV_S_FMT");
        CloseAllFds();
        return -1;
    };
    if(xioctl(subdev_fd, VIDIOC_SUBDEV_G_FMT, &fmt) == -1){
        perror("VIDIOC_SUBDEV_G_FMT");
        CloseAllFds();
        return -1;
    };

     printf("✅ Sensor format set to: %ux%u code=0x%08X\n",
           fmt.format.width, fmt.format.height, fmt.format.code);

    real_width = fmt.format.width;
    real_height = fmt.format.height;

    if(work_width == 0 || work_height == 0){
        work_width  = real_width;
        work_height = real_height;
    };


    ////FORMATING

    //CAM

    if(V4L2SetRes(cam_fd,true, real_width, real_height) == false){
        CloseAllFds();
        return -1;
    }

    if(V4L2SetFormat(cam_fd,true,V4L2_PIX_FMT_SRGGB10) == false){
        CloseAllFds();
        return -1;
    }

    //

    //CAM_CAPTURE
    if(V4L2SetRes(cam_capture_fd,true, work_width, work_height) == false){
        CloseAllFds();
        return -1;
    }

    if(V4L2SetFormat(cam_capture_fd,true,V4L2_PIX_FMT_RGB565) == false){
        CloseAllFds();
        return -1;
    }
    //


    //JPEG
    if(V4L2SetResMP(jpeg_fd,1,(uint8_t[]){3},true, work_width, work_height) == false){
        CloseAllFds();
        return -1;
    }

    if(V4L2SetResMP(jpeg_fd,1,(uint8_t[]){2},false, work_width, work_height) == false){
        CloseAllFds();
        return -1;
    }
    if(V4L2SelectCropMP(jpeg_fd,false,0,0,work_width,work_height) == false){
        CloseAllFds();
        return -1;
    }

    //JPEG
    /////


    ////BUFFERS
    //CAM
    if(V4L2RequestBuffers(cam_fd,true,V4L2_MEMORY_MMAP,2) == false){
        CloseAllFds();
        return -1;
    };

    for (int i = 0; i < 2; i++) {
        struct v4l2_buffer buf = {0};
        struct v4l2_plane planes[VIDEO_MAX_PLANES] = {0};

        buf.type   = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index  = i;

        CHECK(xioctl(cam_fd, VIDIOC_QUERYBUF, &buf));

        void *ptr = mmap(NULL, buf.length,
                         PROT_READ | PROT_WRITE,
                         MAP_SHARED,
                         cam_fd, buf.m.offset);

        // 3. Queue the buffer
        CHECK(xioctl(cam_fd, VIDIOC_QBUF, &buf));
    }

    if(xioctl(cam_fd,VIDIOC_STREAMON,&type) == -1){
        perror("CAM_FD::VIDIOC_STREAMON");
        CloseAllFds();
        return -1;
    };

    printf("camera starting warming up for 2 seconds\n");
    sleep(2);
    printf("camera started\n");

    //
    //CAM_CAPTURE

    v4l2_buffer buffer = {0};

    if(V4L2RequestBuffers(cam_capture_fd,true,V4L2_MEMORY_MMAP,2) == false){
        CloseAllFds();
        return -1;
    };

    memset(&buffer, 0, sizeof(buffer));
    buffer.index = 0;
    buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buffer.memory = V4L2_MEMORY_MMAP;


    if(xioctl(cam_capture_fd,VIDIOC_QBUF,&buffer) == -1){
        perror("CAM_CAPTURE_FD::VIDIOC_QBUF");
        CloseAllFds();
        return -1;

    };

    int dma_fd = -1;
    v4l2_exportbuffer exp = {0};
    memset(&exp, 0, sizeof(exp));
    exp.type  = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    exp.index = 0;

    if(xioctl(cam_capture_fd,VIDIOC_EXPBUF,&exp) == -1){
        perror("VIDIOC_EXPBUF");
        CloseAllFds();
        return -1;
    };

    dma_fd = exp.fd;

    if(xioctl(cam_capture_fd,VIDIOC_STREAMON,&type) == -1){
        perror("CAM_CAPTURE_FD::VIDIOC_STREAMON");
        CloseAllFds();
        return -1;
    };


    //
    //JPEG

    if(V4L2RequestBuffersMP(jpeg_fd,false,V4L2_MEMORY_DMABUF,1) == false){
        CloseAllFds();
        return -1;
    };

    v4l2_plane plane = {0};
    memset(&buffer, 0, sizeof(buffer));
    memset(&plane, 0, sizeof(plane));

    buffer.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    buffer.memory = V4L2_MEMORY_DMABUF;
    buffer.m.planes = &plane;
    buffer.index = 0;
    buffer.length = 1;

    if(xioctl(jpeg_fd,VIDIOC_QUERYBUF,&buffer) == -1){
        perror("JPEG::VIDIOC_QUERYBUF");
        return -1;
    };

    plane.m.fd = dma_fd;
    plane.length = work_width*work_height*2;

    if(xioctl(jpeg_fd,VIDIOC_QBUF,&buffer) == -1){
        perror("JPEG::VIDIOC_QBUF::OUTPUT");
        return -1;

    };

    type =V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    if(xioctl(jpeg_fd,VIDIOC_STREAMON,&type) == -1){
        perror("JPEG_FD::VIDIOC_STREAMON::OUTPUT");
        CloseAllFds();
        return -1;
    };


    if(V4L2RequestBuffersMP(jpeg_fd,true,V4L2_MEMORY_MMAP,1) == false){
        CloseAllFds();
        return -1;
    };

    struct v4l2_buffer buf = {0};
    struct v4l2_plane planes[VIDEO_MAX_PLANES];
    memset(&buffer, 0, sizeof(buf));
    memset(&planes, 0, sizeof(planes));

    buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    buf.memory = V4L2_MEMORY_MMAP;
    buf.index = 0;
    buf.length = 1;
    buf.m.planes = planes;

    if(xioctl(jpeg_fd, VIDIOC_QUERYBUF, &buf) == -1){
        perror("JPEG::VIDIOC_QUERYBUF");
        CloseAllFds();
        return -1;
    };


    void *capture_ptr = mmap(NULL, buf.m.planes[0].length,
                             PROT_READ | PROT_WRITE, MAP_SHARED,
                             jpeg_fd, buf.m.planes[0].m.mem_offset);


    if(xioctl(jpeg_fd,VIDIOC_QBUF,&buf) == -1){
        perror("JPEG_FD::VIDIOC_QBUF::CAPTURE");
        CloseAllFds();
        return -1;
    };

    type =V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    if(xioctl(jpeg_fd,VIDIOC_STREAMON,&type) == -1){
        perror("JPEG_FD::VIDIOC_STREAMON::CAPTURE");
        CloseAllFds();
        return -1;
    };

    struct v4l2_buffer isp_buf = {0};
    isp_buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    isp_buf.memory = V4L2_MEMORY_MMAP;
    CHECK(xioctl(cam_capture_fd, VIDIOC_DQBUF, &isp_buf));
    printf("✅ ISP finished writing RGB buffer\n");

    //
    ////
    ////STREAMING



    memset(&buffer, 0, sizeof(buffer));
    buffer.index = 0;
    buffer.memory = V4L2_MEMORY_MMAP;
    buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;




    ////

    /*

    memset(&buffer, 0, sizeof(buffer));
    buffer.index = 0;
    buffer.memory = V4L2_MEMORY_MMAP;
    buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if(xioctl(cam_fd,VIDIOC_DQBUF,&buffer) == -1){
        perror("CAM_FD::VIDIOC_DQBUF");
        CloseAllFds();
        return -1;
    };
    printf("DQ CAM\n");



    memset(&buffer, 0, sizeof(buffer));
    buffer.index = 0;
    buffer.memory = V4L2_MEMORY_MMAP;
    buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    if(xioctl(cam_capture_fd,VIDIOC_DQBUF,&buffer) == -1){
        perror("CAM_CAPTURE_FD::VIDIOC_DQBUF");
        CloseAllFds();
        return -1;
    };
    printf("DQ CAM CAPTURE\n");


    */

    struct v4l2_buffer dqbuf = {0};
    struct v4l2_plane dqplane[VIDEO_MAX_PLANES] = {0};
    memset(&dqbuf,0,sizeof(dqbuf));
    memset(dqplane,0,sizeof(dqplane));

    dqbuf.type     = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    dqbuf.memory   = V4L2_MEMORY_MMAP;
    dqbuf.index    = 0;
    dqbuf.length   = 1;
    dqbuf.m.planes = dqplane;

    if(xioctl(jpeg_fd,VIDIOC_DQBUF,&dqbuf) == -1){
        perror("JPEG_FD::VIDIOC_DQBUF");
        CloseAllFds();
        return -1;
    };
    printf("DQ JPEG\n");

    FILE *out = fopen("frame.jpeg", "wb");
    fwrite(capture_ptr, dqbuf.m.planes[0].bytesused, 1, out);
    fclose(out);


    /*

    for(int i=0;i<4;i++){


    };
    */


    printf("Close\n");
    CloseAllFds();
}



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
        fmt.fmt.pix_mp.plane_fmt[0].sizeimage = width * height;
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





