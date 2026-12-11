# ============================================================================
# Payload Module
# Transport-neutral payload capability and command routing
# ============================================================================

target_sources(${CMAKE_PROJECT_NAME}
    PRIVATE
        MavlinkPayloadBackend.cc
        MavlinkPayloadBackend.h
        MT11PayloadBackend.cc
        MT11PayloadBackend.h
        NetworkPayloadDiscovery.cc
        NetworkPayloadDiscovery.h
        Payload.cc
        Payload.h
        PayloadBackend.h
        PayloadManager.cc
        PayloadManager.h
        PayloadTypes.h
        SiyiA8PayloadBackend.cc
        SiyiA8PayloadBackend.h
        SiyiProtocol.cc
        SiyiProtocol.h
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
