cmake_minimum_required(VERSION 3.19)
project(FaceAttendanceServer LANGUAGES CXX)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(THIRD_PARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../thirdParty")

if(NOT OpenCV_DIR)
    if(WIN32)
        set(OpenCV_DIR "${THIRD_PARTY_DIR}/opencv/opencv-windows/")
    elseif(UNIX)
        set(OpenCV_DIR "${THIRD_PARTY_DIR}/opencv/opencv-ubuntu/lib/cmake/opencv4")
    endif()
endif()

find_package(OpenCV REQUIRED)
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Widgets Sql Network WebSockets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Widgets Sql Network WebSockets)
qt_standard_project_setup()
add_subdirectory(
    "${THIRD_PARTY_DIR}/QXlsx"
    "${CMAKE_BINARY_DIR}/QXlsx-build"
)

qt_add_executable(FaceAttendanceServer
    WIN32 MACOSX_BUNDLE
    main.cpp
    MainWindow.h MainWindow.cpp MainWindow.ui
    EmployeeRegister.h EmployeeRegister.cpp EmployeeRegister.ui
    ChatBubbleWidget.h ChatBubbleWidget.cpp
    DatabaseManager.h DatabaseManager.cpp
    SqlConnPool.h SqlConnPool.cpp
    Log.h Log.cpp
    HttpServer.h HttpServer.cpp
    WebSocketServer.h WebSocketServer.cpp
    JwtUtil.h JwtUtil.cpp
    AiTypes.h
    FaceAligner.h FaceAligner.cpp
    FaceDetector.h FaceDetector.cpp
    FaceEmbedding.h FaceEmbedding.cpp
    ThreadPool.h ThreadPool.cpp
    AIAnalysisManager.h AIAnalysisManager.cpp
)
target_link_libraries(FaceAttendanceServer
    PRIVATE
        Qt::Core
        Qt::Widgets
        Qt::Sql
        Qt::Network
        Qt::WebSockets
        ${OpenCV_LIBS}
        QXlsx::QXlsx
)

target_include_directories(FaceAttendanceServer
    PRIVATE
        ${OpenCV_INCLUDE_DIRS}
        ${CMAKE_SOURCE_DIR}
)

target_compile_definitions(FaceAttendanceServer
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
    target_compile_definitions(FaceAttendanceServer
        PRIVATE
            FACE_ATTENDANCE_WITH_ONNXRUNTIME
    )
    target_include_directories(FaceAttendanceServer
        PRIVATE
            ${ONNXRUNTIME_INCLUDE_DIR}
    )
    target_link_libraries(FaceAttendanceServer
        PRIVATE
            ${ONNXRUNTIME_LIBRARY}
    )
else()
    message(FATAL_ERROR "ONNXRuntime not found: ${ONNXRUNTIME_DIR}")
endif()

if(WIN32)
    add_custom_command(TARGET FaceAttendanceServer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${THIRD_PARTY_DIR}/opencv/opencv-windows/x64/vc17/bin"
           $<TARGET_FILE_DIR:FaceAttendanceServer>
    )
    add_custom_command(TARGET FaceAttendanceServer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${THIRD_PARTY_DIR}/onnxruntime/onnxruntime-windows/lib"
            $<TARGET_FILE_DIR:FaceAttendanceServer>
    )
endif()

install(TARGETS FaceAttendanceServer
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET FaceAttendanceServer
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
