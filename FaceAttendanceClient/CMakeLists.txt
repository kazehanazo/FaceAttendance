cmake_minimum_required(VERSION 3.19)
project(FaceAttendanceClient LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(THIRD_PARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../thirdParty")

if(NOT OpenCV_DIR)
    if(WIN32)
        #set(OpenCV_DIR "D:\opencv\opencv\build")
        set(OpenCV_DIR "${THIRD_PARTY_DIR}/opencv/opencv-windows/")
    elseif(UNIX)
        set(OpenCV_DIR "${THIRD_PARTY_DIR}/opencv/opencv-ubuntu/lib/cmake/opencv4")
    endif()
endif()

find_package(OpenCV REQUIRED)
message(STATUS "OpenCV_DIR=${OpenCV_DIR}")
message(STATUS "OpenCV_VERSION=${OpenCV_VERSION}")
message(STATUS "OpenCV_LIBS=${OpenCV_LIBS}")
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Widgets Sql Network WebSockets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Widgets Sql Network WebSockets)

set(CMAKE_AUTORCC ON)

qt_standard_project_setup()

qt_add_executable(FaceAttendanceClient
    WIN32 MACOSX_BUNDLE
    icon.qrc
    main.cpp
    MainWindow.h MainWindow.cpp MainWindow.ui
    ServerConfig.h ServerConfig.cpp
    CameraWorker.h CameraWorker.cpp
    DatabaseManager.h DatabaseManager.cpp
    SyncWorker.h SyncWorker.cpp
    NetworkManager.h NetworkManager.cpp
    LocalAiWorker.h LocalAiWorker.cpp
    FaceDetector.h FaceDetector.cpp
    AiTypes.h
    LivenessDetector.h LivenessDetector.cpp
    FaceEmbedding.h FaceEmbedding.cpp
    FaceAligner.h FaceAligner.cpp
)

target_link_libraries(FaceAttendanceClient
    PRIVATE
        Qt::Core
        Qt::Widgets
        Qt::Sql
        Qt::Network
        Qt::WebSockets
        ${OpenCV_LIBS}
)

target_include_directories(FaceAttendanceClient
    PRIVATE
        ${OpenCV_INCLUDE_DIRS}
)

target_compile_definitions(FaceAttendanceClient
    PRIVATE
        FACE_ATTENDANCE_PROJECT_ROOT="${CMAKE_CURRENT_SOURCE_DIR}"
)

if(NOT ONNXRUNTIME_DIR)
    if(WIN32)
        set(ONNXRUNTIME_DIR "${THIRD_PARTY_DIR}/onnxruntime/onnxruntime-windows")
    elseif(UNIX)
        set(ONNXRUNTIME_DIR "${THIRD_PARTY_DIR}/onnxruntime/onnxruntime-ubuntu")
    endif()
endif()
find_path(
    ONNXRUNTIME_INCLUDE_DIR onnxruntime_cxx_api.h
    HINTS "${ONNXRUNTIME_DIR}/include"
)
find_library(
    ONNXRUNTIME_LIBRARY onnxruntime
    HINTS "${ONNXRUNTIME_DIR}/lib"
)
if(ONNXRUNTIME_INCLUDE_DIR AND ONNXRUNTIME_LIBRARY)
    target_compile_definitions(FaceAttendanceClient
        PRIVATE
            FACE_ATTENDANCE_WITH_ONNXRUNTIME
    )
    target_include_directories(FaceAttendanceClient
        PRIVATE
            ${ONNXRUNTIME_INCLUDE_DIR}
    )
    target_link_libraries(FaceAttendanceClient
        PRIVATE
            ${ONNXRUNTIME_LIBRARY}
    )
else()
    message(FATAL_ERROR "ONNXRuntime not found: ${ONNXRUNTIME_DIR}")
endif()

if(WIN32)
    add_custom_command(TARGET FaceAttendanceClient POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${THIRD_PARTY_DIR}/opencv/opencv-windows/x64/vc17/bin"
           $<TARGET_FILE_DIR:FaceAttendanceClient>
    )
    add_custom_command(TARGET FaceAttendanceClient POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${THIRD_PARTY_DIR}/onnxruntime/onnxruntime-windows/lib"
            $<TARGET_FILE_DIR:FaceAttendanceClient>
    )
endif()

install(TARGETS FaceAttendanceClient
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET FaceAttendanceClient
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
