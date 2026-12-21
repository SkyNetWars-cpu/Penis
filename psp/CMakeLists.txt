cmake_minimum_required(VERSION 3.14)
project(AutonomousCity LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O2 -G0 -Wall -fno-exceptions -fno-rtti")

add_executable(${PROJECT_NAME}
    src/main.cpp
    src/GameCore.cpp
    src/CityGenerator.cpp
    src/RoadNetwork.cpp
    src/NavigationSystem.cpp
    src/TrafficManager.cpp
    src/VehiclePhysics.cpp
    src/TrafficRules.cpp
    src/VehicleAI.cpp
    src/PedestrianManager.cpp
    src/PassengerSystem.cpp
    src/TaxiDispatch.cpp
    src/EventSystem.cpp
    src/WeatherSystem.cpp
    src/TimeSystem.cpp
    src/CameraSystem.cpp
    src/EconomySystem.cpp
    src/SaveSystem.cpp
    src/PerformanceManager.cpp
    src/DialogueSystem.cpp
    src/TtsEngine.cpp
    src/Textures.cpp
    src/CityRenderer.cpp
    src/AudioManager.cpp
)

target_include_directories(${PROJECT_NAME} PRIVATE src)

target_link_libraries(${PROJECT_NAME} PRIVATE
    pspgu
    pspgum
    pspctrl
    pspaudio
    psppower
    psprtc
    pspdisplay
    pspge
    pspdebug
    m
)

if(COMMAND create_pbp_file)
    create_pbp_file(
        TARGET ${PROJECT_NAME}
        TITLE "AUTONOMOUS CITY: STREET LIFE"
        VERSION "01.00"
    )
endif()
