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

// Helper for ioctl calls
static int xioctl(int fd, int request, void *arg) {
    int r;
    do { r = ioctl(fd, request, arg); } while (r == -1 && errno == EINTR);
    return r;
}

static const char CAM_DEVICE[]  = "/dev/video0";
static const char CAM_CAPTURE_DEVICE[]  = "/dev/video21";
static const char CAM_SUB_DEVICE[]  = "/dev/v4l-subdev0";
static const char CAM_MEDIABUS[] = "/dev/media0";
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





