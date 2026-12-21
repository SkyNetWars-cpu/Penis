TARGET = AutonomousCity
OBJS = src/main.o src/city.o src/simulation.o src/renderer.o src/audio.o

INCDIR = src
CFLAGS = -O2 -G0 -Wall -fno-strict-aliasing
CXXFLAGS = $(CFLAGS) -std=c++17 -fno-exceptions -fno-rtti
ASFLAGS = $(CFLAGS)

LIBDIR =
LDFLAGS =
LIBS = -lpspgu -lpspgum -lpspctrl -lpspaudio -lpsppower -lpsprtc -lpspdisplay -lpspge -lpspdebug -lstdc++ -lm

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = AUTONOMOUS CITY: STREET LIFE
PSP_FW_VERSION = 660
BUILD_PRX = 1

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
