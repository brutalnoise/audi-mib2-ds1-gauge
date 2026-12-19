#!/bin/sh
# Builds the DS1 gauge app for the Audi MIB2 High (QNX 6.5, ARMv7) with clang + lld.
# No QNX SDK needed: the program is linked against stub libraries that only
# carry the right names; the MMI's real libraries are loaded at run time.
set -e
cd "$(dirname "$0")"
mkdir -p build stubs
T="--target=armv7a-none-eabi -mfloat-abi=softfp -mfpu=vfpv3-d16 -marm"
CF="$T -O2 -fno-builtin -fno-stack-protector -ffreestanding -fno-exceptions"
mkstub() { so=$1; shift; f=stubs/$so.c; : > $f; for s in "$@"; do echo "void $s(void){}" >> $f; done
  clang $T -fPIC -fno-builtin -w -c -o stubs/$so.o $f
  ld.lld -shared -soname $so -o stubs/$so stubs/$so.o --hash-style=sysv; }
mkstub libc.so.3 _init_libc exit _exit fopen fprintf fclose fflush fread fwrite printf atoi clock_gettime nanosleep close ioctl access signal system unlink rename mkdir time localtime utime
mkstub libsocket.so.3 socket connect send recv
mkstub libEGL.so eglGetDisplay eglInitialize eglChooseConfig eglCreateWindowSurface eglCreateContext eglMakeCurrent eglSwapBuffers eglGetError eglDestroySurface eglDestroyContext eglTerminate
mkstub libKD.so kdInitializeNV kdTerminateNV kdCreateWindow kdSetWindowPropertycv kdSetWindowPropertyiv kdRealizeWindow kdDestroyWindow
mkstub libGLESv2.so glViewport glClearColor glClear glCreateShader glShaderSource glCompileShader glGetShaderiv glGetShaderInfoLog glCreateProgram glAttachShader glBindAttribLocation glLinkProgram glGetProgramiv glUseProgram glGetUniformLocation glUniform1i glGenTextures glBindTexture glTexParameteri glPixelStorei glTexImage2D glTexSubImage2D glVertexAttribPointer glEnableVertexAttribArray glDrawArrays
clang $T -c -o build/start.o src/start.S
for f in core perf render fonts logger keys health plat_qnx bootedit nettools aeabi; do clang $CF -c -o build/$f.o src/$f.c; done
ld.lld -o build/ds1gauge --dynamic-linker /usr/lib/ldqnx.so.2 -e _start --hash-style=sysv \
  --image-base=0x100000 -z norelro --no-rosegment -z max-page-size=0x1000 \
  build/start.o build/core.o build/perf.o build/render.o build/fonts.o build/logger.o build/keys.o build/health.o build/plat_qnx.o build/bootedit.o build/nettools.o build/aeabi.o \
  stubs/libKD.so stubs/libEGL.so stubs/libGLESv2.so stubs/libsocket.so.3 stubs/libc.so.3
echo "built build/ds1gauge"
