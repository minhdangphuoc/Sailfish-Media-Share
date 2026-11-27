add_library(mediashare STATIC
    core/transport.cpp
    core/peerregistry.cpp
    core/transfersession.cpp
    core/filetransfer.cpp
    core/transportmanager.cpp
    core/faketransport.cpp
    transports/localsend/messages.cpp
    transports/localsend/discovery.cpp
    transports/localsend/client.cpp
    transports/localsend/certificate.cpp
    transports/localsend/httpserver.cpp
    transports/localsend/webshare.cpp
    transports/localsend/receiveserver.cpp
    transports/localsend/localsendtransport.cpp
    transports/airdrop/airdropbackend.cpp
    transports/airdrop/airdroptransport.cpp
)
target_include_directories(mediashare PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/core
    ${CMAKE_CURRENT_SOURCE_DIR}/transports/localsend
    ${CMAKE_CURRENT_SOURCE_DIR}/transports/airdrop
)
target_link_libraries(mediashare PUBLIC Qt5::Core Qt5::Network)
include(transports/quickshare/quickshare.cmake)

add_executable(mediashare-cli cli/main.cpp)
target_link_libraries(mediashare-cli PRIVATE mediashare)

add_subdirectory(daemon)
