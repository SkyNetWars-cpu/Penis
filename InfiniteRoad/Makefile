TARGET = InfiniteRoad
OBJS = \
	src/core/main.o \
	src/core/Game.o \
	src/core/MemoryManager.o \
	src/core/PerformanceMonitor.o \
	src/world/BiomeGenerator.o \
	src/world/AntiRepeatSystem.o \
	src/world/RoadGenerator.o \
	src/world/TerrainGenerator.o \
	src/world/RoadMeshBuilder.o \
	src/world/EnvironmentGenerator.o \
	src/world/EventGenerator.o \
	src/world/WorldStreamer.o \
	src/vehicle/Suspension.o \
	src/vehicle/VehiclePhysics.o \
	src/vehicle/VehicleController.o \
	src/vehicle/Vehicle.o \
	src/traffic/TrafficVehicle.o \
	src/traffic/TrafficAI.o \
	src/traffic/TrafficManager.o \
	src/environment/TimeOfDay.o \
	src/environment/WeatherSystem.o \
	src/graphics/TextureManager.o \
	src/graphics/Culling.o \
	src/graphics/LODManager.o \
	src/graphics/Camera.o \
	src/graphics/PSPGU.o \
	src/graphics/Renderer.o \
	src/audio/AudioLoader.o \
	src/audio/AudioMixer.o \
	src/audio/AudioManager.o \
	src/ui/HUD.o \
	src/ui/Menu.o

INCDIR = src
CFLAGS = -O2 -G0 -Wall -Wextra -fno-exceptions -fno-rtti
CXXFLAGS = $(CFLAGS) -std=c++17
ASFLAGS = $(CFLAGS)

LIBDIR =
LDFLAGS =
LIBS = -lpspgu -lpspgum -lpspctrl -lpspaudio -lpsppower -lpsprtc -lpspdisplay -lpspge -lpspdebug -lstdc++ -lm

BUILD_PRX = 1
PSP_FW_VERSION = 660
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Infinite Road

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
