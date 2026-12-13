# Distributed under the OSI-approved BSD 3-Clause License.  See accompanying
# file Copyright.txt or https://cmake.org/licensing for details.

cmake_minimum_required(VERSION 3.5)

file(MAKE_DIRECTORY
  "/home/tim/vulkan-starter-app/lab_03/build/_deps/vulkanmemoryallocator-src"
  "/home/tim/vulkan-starter-app/lab_03/build/_deps/vulkanmemoryallocator-build"
  "/home/tim/vulkan-starter-app/lab_03/build/_deps/vulkanmemoryallocator-subbuild/vulkanmemoryallocator-populate-prefix"
  "/home/tim/vulkan-starter-app/lab_03/build/_deps/vulkanmemoryallocator-subbuild/vulkanmemoryallocator-populate-prefix/tmp"
  "/home/tim/vulkan-starter-app/lab_03/build/_deps/vulkanmemoryallocator-subbuild/vulkanmemoryallocator-populate-prefix/src/vulkanmemoryallocator-populate-stamp"
  "/home/tim/vulkan-starter-app/lab_03/build/_deps/vulkanmemoryallocator-subbuild/vulkanmemoryallocator-populate-prefix/src"
  "/home/tim/vulkan-starter-app/lab_03/build/_deps/vulkanmemoryallocator-subbuild/vulkanmemoryallocator-populate-prefix/src/vulkanmemoryallocator-populate-stamp"
)

set(configSubDirs )
foreach(subDir IN LISTS configSubDirs)
    file(MAKE_DIRECTORY "/home/tim/vulkan-starter-app/lab_03/build/_deps/vulkanmemoryallocator-subbuild/vulkanmemoryallocator-populate-prefix/src/vulkanmemoryallocator-populate-stamp/${subDir}")
endforeach()
if(cfgdir)
  file(MAKE_DIRECTORY "/home/tim/vulkan-starter-app/lab_03/build/_deps/vulkanmemoryallocator-subbuild/vulkanmemoryallocator-populate-prefix/src/vulkanmemoryallocator-populate-stamp${cfgdir}") # cfgdir has leading slash
endif()
