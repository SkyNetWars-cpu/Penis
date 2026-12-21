TARGET = AutonomousCity
OBJS = src/main.o src/GameCore.o src/CityGenerator.o src/RoadNetwork.o src/NavigationSystem.o \
       src/TrafficManager.o src/VehiclePhysics.o src/TrafficRules.o src/VehicleAI.o \
       src/PedestrianManager.o src/PassengerSystem.o src/TaxiDispatch.o src/EventSystem.o \
       src/WeatherSystem.o src/TimeSystem.o src/CameraSystem.o src/EconomySystem.o \
       src/SaveSystem.o src/PerformanceManager.o src/DialogueSystem.o src/TtsEngine.o \
       src/Textures.o src/CityRenderer.o src/AudioManager.o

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
