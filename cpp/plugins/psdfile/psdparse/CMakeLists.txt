cmake_minimum_required(VERSION 3.19)

project(psdparse)

add_library(${PROJECT_NAME} STATIC
	bmp.cpp
	psddesc.cpp
	psdfile.cpp
	psdimage.cpp
	psdlayer.cpp
	psdparse.cpp
	psdresource.cpp
)

find_package(Boost COMPONENTS iostreams REQUIRED CONFIG)

target_link_libraries(${PROJECT_NAME} PRIVATE
	krkr2plugin Boost::iostreams
)