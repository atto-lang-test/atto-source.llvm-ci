# libtenantvm: the tenant-VM core behind its C API, for hosts in other languages to load.
#   cmake -S tools/tenant-vm -B build/tenantvm && cmake --build build/tenantvm
cmake_minimum_required(VERSION 3.20)
project(tenantvm LANGUAGES C CXX)
find_package(Threads REQUIRED)
set(TENANT_VM_SOURCES "${CMAKE_CURRENT_LIST_DIR}/../../src/main/cpp")
add_library(tenantvm SHARED
    "${TENANT_VM_SOURCES}/oreslang/runtime/TenantVm.cpp"
    "${TENANT_VM_SOURCES}/oreslang/runtime/TenantVmGuestLoader.cpp"
    "${TENANT_VM_SOURCES}/oreslang/runtime/TenantVmTypes.cpp"
    "${TENANT_VM_SOURCES}/oreslang/runtime/TenantVmFiles.cpp"
    "${TENANT_VM_SOURCES}/oreslang/runtime/TenantVmHttp.cpp"
    "${TENANT_VM_SOURCES}/oreslang/runtime/TenantVmHttpPolicy.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../native/src/host_fs_broker.c"
    "${TENANT_VM_SOURCES}/oreslang/runtime/TenantVmCApi.cpp")
target_include_directories(tenantvm PUBLIC "${TENANT_VM_SOURCES}" PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../native/include")
target_compile_features(tenantvm PRIVATE cxx_std_17)
target_compile_definitions(tenantvm PRIVATE TENANT_VM_C_API_EXPORT)
# Only the C API is exported, so nobody can come to depend on the C++ inside it.
set_target_properties(tenantvm PROPERTIES C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
target_link_libraries(tenantvm PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
# Without OpenSSL 3, tenants cannot call https servers.
option(TENANT_VM_REQUIRE_TLS "Refuse to build without OpenSSL 3" OFF)
find_package(OpenSSL 3 QUIET COMPONENTS SSL Crypto)
if(OpenSSL_FOUND)
    target_compile_definitions(tenantvm PRIVATE TENANT_VM_HAVE_TLS)
    target_link_libraries(tenantvm PRIVATE OpenSSL::SSL OpenSSL::Crypto)
elseif(TENANT_VM_REQUIRE_TLS)
    message(FATAL_ERROR "TENANT_VM_REQUIRE_TLS is on, and OpenSSL 3 was not found")
else()
    message(STATUS "libtenantvm without TLS: OpenSSL 3 was not found")
endif()
