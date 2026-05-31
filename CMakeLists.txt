cmake_minimum_required(VERSION 3.14)
project(DBMS VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(COMMON_SOURCES
    src/core/Database.cpp
    src/core/DBMS.cpp
    src/core/Table.cpp
    src/core/Row.cpp
    src/parser/Parser.cpp
    src/parser/SqlLexer.cpp
    src/parser/SqlAst.cpp
    src/parser/SqlAstParser.cpp
    src/utils/Json.cpp
    src/utils/PatternMatcher.cpp
    src/utils/ManualCrypto.cpp
    src/utils/ManualString.cpp
    src/utils/ManualFileSystem.cpp
    src/server/Server.cpp
    src/server/Telemetry.cpp
    src/server/AccessLogger.cpp
    src/server/StorageNodeManager.cpp
    src/auth/AuthManager.cpp
    src/auth/JWT.cpp
)

set(HEADERS
    src/core/Database.h
    src/core/DBMS.h
    src/core/Row.h
    src/core/Table.h
    src/core/TaskManager.h
    src/index/BStarPlusTree.h
    src/parser/Parser.h
    src/parser/SqlToken.h
    src/parser/SqlLexer.h
    src/parser/SqlAst.h
    src/parser/SqlAstParser.h
    src/utils/Json.h
    src/utils/PatternMatcher.h
    src/utils/ManualCrypto.h
    src/utils/ManualString.h
    src/utils/ManualFileSystem.h
    src/server/Server.h
    src/server/AccessLogger.h
    src/server/StorageNodeManager.h
)

add_executable(dbms src/main.cpp ${COMMON_SOURCES} ${HEADERS})
add_executable(db_server src/server_main.cpp ${COMMON_SOURCES} ${HEADERS})
add_executable(db_client src/client/Client.cpp src/utils/ManualString.cpp)

target_include_directories(dbms PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_include_directories(db_server PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_include_directories(db_client PRIVATE ${CMAKE_SOURCE_DIR}/src)

if(MSVC)
    target_compile_options(dbms PRIVATE /W4)
    target_compile_options(db_server PRIVATE /W4)
    target_compile_options(db_client PRIVATE /W4)
else()
    target_compile_options(dbms PRIVATE -Wall -Wextra -pedantic)
    target_compile_options(db_server PRIVATE -Wall -Wextra -pedantic)
    target_compile_options(db_client PRIVATE -Wall -Wextra -pedantic)
endif()