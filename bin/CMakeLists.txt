add_executable (bedrock ${CMAKE_CURRENT_SOURCE_DIR}/bedrock.cpp)
target_link_libraries (bedrock bedrock-server)
target_include_directories (bedrock PRIVATE ${TCLAP_INCLUDE_DIR})

add_executable (bedrock-query ${CMAKE_CURRENT_SOURCE_DIR}/bedrock-query.cpp)
target_link_libraries (bedrock-query bedrock-client ${OPTIONAL_SSG} ${OPTIONAL_FLOCK})
target_include_directories (bedrock-query PRIVATE ${TCLAP_INCLUDE_DIR})

add_executable (bedrock-shutdown ${CMAKE_CURRENT_SOURCE_DIR}/bedrock-shutdown.cpp)
target_link_libraries (bedrock-shutdown bedrock-client ${OPTIONAL_SSG} ${OPTIONAL_FLOCK})
target_include_directories (bedrock-shutdown PRIVATE ${TCLAP_INCLUDE_DIR})

install (TARGETS bedrock DESTINATION bin)
install (TARGETS bedrock-query DESTINATION bin)
install (TARGETS bedrock-shutdown DESTINATION bin)

add_executable (bedrock-snapshot ${CMAKE_CURRENT_SOURCE_DIR}/bedrock-snapshot.cpp)
target_link_libraries (bedrock-snapshot bedrock-client)
target_include_directories (bedrock-snapshot PRIVATE ${TCLAP_INCLUDE_DIR})

add_executable (bedrock-restore ${CMAKE_CURRENT_SOURCE_DIR}/bedrock-restore.cpp)
target_link_libraries (bedrock-restore bedrock-client)
target_include_directories (bedrock-restore PRIVATE ${TCLAP_INCLUDE_DIR})

install (TARGETS bedrock-snapshot DESTINATION bin)
install (TARGETS bedrock-restore DESTINATION bin)
