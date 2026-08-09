ubuntu 25.04 vmware

sudo apt install git lftp
sudo apt install gcc g++ make cmake
sudo apt install gedit

sudo apt install pkg-config
sudo apt install libsdl2-dev
sudo apt install libavutil-dev libjpeg-dev libboost-dev libboost-locale-dev libfmt-dev libspdlog-dev libonig-dev
sudo apt install libuchardet-dev libunrar-dev libarchive-dev libminizip-dev libfreetype-dev libtinyxml2-dev
sudo apt install libavutil-dev libavfilter-dev libavformat-dev libavcodec-dev libswscale-dev libswresample-dev
sudo apt install libvorbis-dev libopus-dev libopusfile-dev libopenal-dev libwebp-dev libjxr-dev libturbojpeg0-dev libopencv-dev libhwy-dev
sudo apt install libboost-iostreams-dev libargparse-dev
sudo apt install bison

==================

mkdir build
cd build
cmake ..
make -j8
make VERBOSE=1

./krkr2 `realpath ../data.xp3`
gdb --args ./krkr2 `realpath ../data.xp3`

======

sudo apt install git lftp gcc g++ make cmake gedit bison pkg-config 

sudo apt install libsdl2-dev libboost-dev libboost-locale-dev libfmt-dev libspdlog-dev libonig-dev libuchardet-dev libunrar-dev libarchive-dev libminizip-dev libfreetype-dev libtinyxml2-dev libavutil-dev libavfilter-dev libavformat-dev libavcodec-dev libswscale-dev libswresample-dev libvorbis-dev libopus-dev libopusfile-dev libopenal-dev libwebp-dev libjxr-dev libopencv-dev libhwy-dev libboost-iostreams-dev libargparse-dev

sudo apt install libturbojpeg0-dev 

(x) sudo apt install libjpeg-dev 


=====


/usr/bin/c++ -Wl,--dependency-file=CMakeFiles/krkr2.dir/link.d CMakeFiles/krkr2.dir/platforms/linux/main.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psdfile/main.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psdfile/psdclass.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psdfile/psdclass_loadmem.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psdfile/psdclass_loadstream.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psdfile/psdclass_loadstreambase.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psbfile/main.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psbfile/PSBValue.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psbfile/PSBFile.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psbfile/PSBStreamDecompress.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psbfile/PSBLz4Stream.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psbfile/PSBMedia.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psbfile/PSBMediaRegistry.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psbfile/types/PimgType.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psbfile/types/MotionType.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psbfile/types/ScnType.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psbfile/types/ImageType.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psbfile/types/MmoType.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psbfile/types/ArchiveType.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psbfile/types/SoundArchiveType.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/psbfile/resources/ImageMetadata.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/motionplayer/main.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/kagparserex/kagparserex_plugin.cpp.o CMakeFiles/krkr2.dir/cpp/plugins/fstat/main.cpp.o -o krkr2  cpp/plugins/libkrkr2plugin.a bridge/engine_api/libengine_api.a cpp/plugins/libkrkr2plugin.a cpp/plugins/psdfile/libpsdfile.a cpp/plugins/psbfile/libpsbfile.a cpp/plugins/motionplayer/libmotionplayer.a cpp/plugins/kagparserex/libkagparserex.a cpp/plugins/fstat/libfstat.a cpp/plugins/psdfile/psdparse/libpsdparse.a cpp/plugins/libkrkr2plugin.a cpp/plugins/psdfile/libpsdfile.a cpp/plugins/psbfile/libpsbfile.a cpp/plugins/motionplayer/libmotionplayer.a cpp/plugins/kagparserex/libkagparserex.a cpp/plugins/fstat/libfstat.a cpp/plugins/psdfile/psdparse/libpsdparse.a /usr/lib/x86_64-linux-gnu/libspdlog.so.1.15.1 /usr/lib/x86_64-linux-gnu/libfmt.so.10.1.0 /usr/lib/x86_64-linux-gnu/libfreetype.so /usr/lib/x86_64-linux-gnu/libz.so /usr/lib/x86_64-linux-gnu/libboost_iostreams.so.1.83.0 cpp/core/base/libcore_base_module.a cpp/core/environ/libcore_environ_module.a cpp/core/plugin/libcore_plugin_module.a cpp/core/movie/libcore_movie_module.a cpp/core/sound/libcore_sound_module.a cpp/core/visual/libcore_visual_module.a cpp/core/utils/libcore_utils_module.a cpp/core/base/libcore_base_module.a cpp/core/environ/libcore_environ_module.a cpp/core/plugin/libcore_plugin_module.a cpp/core/movie/libcore_movie_module.a cpp/core/sound/libcore_sound_module.a cpp/core/visual/libcore_visual_module.a cpp/core/utils/libcore_utils_module.a cpp/core/extension/libcore_extension_module.a /usr/lib/x86_64-linux-gnu/libuchardet.so.0.0.8 /usr/lib/x86_64-linux-gnu/libarchive.so /usr/lib/x86_64-linux-gnu/libzstd.a /usr/lib/x86_64-linux-gnu/libtinyxml2.so.10.0.0 /usr/lib/x86_64-linux-gnu/libfreetype.so /usr/lib/x86_64-linux-gnu/libSDL2.so /usr/lib/x86_64-linux-gnu/libavfilter.so /usr/lib/x86_64-linux-gnu/libswscale.so /usr/lib/x86_64-linux-gnu/libavutil.so /usr/lib/x86_64-linux-gnu/libavformat.so /usr/lib/x86_64-linux-gnu/libavcodec.so /usr/lib/x86_64-linux-gnu/libswresample.so /usr/lib/x86_64-linux-gnu/libvorbis.so /usr/lib/x86_64-linux-gnu/libvorbisfile.so /usr/lib/x86_64-linux-gnu/libvorbisenc.so /usr/lib/x86_64-linux-gnu/libopus.so /usr/lib/x86_64-linux-gnu/libopusfile.so /usr/lib/x86_64-linux-gnu/libopenal.so.1.24.2 -lEGL -lGLESv2 /usr/lib/x86_64-linux-gnu/libwebpdecoder.so.3.1.10 /usr/lib/x86_64-linux-gnu/libwebpdemux.so.2.0.16 /usr/lib/x86_64-linux-gnu/libwebp.so.7.1.10 /usr/lib/x86_64-linux-gnu/libsharpyuv.so.0.1.1 -lm /usr/lib/x86_64-linux-gnu/libopencv_imgproc.so.4.10.0 /usr/lib/x86_64-linux-gnu/libopencv_core.so.4.10.0 /usr/lib/x86_64-linux-gnu/liblz4.so.1.10.0 -lxxhash /usr/lib/x86_64-linux-gnu/libfreetype.so /usr/lib/x86_64-linux-gnu/libpng.so /usr/lib/x86_64-linux-gnu/libz.so cpp/core/visual/simd/libtvpgl_simd.a /usr/lib/x86_64-linux-gnu/libhwy.so.1.2.0 cpp/core/tjs2/libtjs2.a /usr/lib/x86_64-linux-gnu/libboost_locale.so.1.83.0 /usr/lib/x86_64-linux-gnu/libboost_chrono.so.1.83.0 /usr/lib/x86_64-linux-gnu/libboost_thread.so.1.83.0 /usr/lib/x86_64-linux-gnu/libboost_atomic.so.1.83.0 /usr/lib/x86_64-linux-gnu/libspdlog.so.1.15.1 /usr/lib/x86_64-linux-gnu/libfmt.so.10.1.0 -lonig /usr/lib/gcc/x86_64-linux-gnu/14/libgomp.so /usr/lib/x86_64-linux-gnu/libpthread.a /usr/lib/x86_64-linux-gnu/libjpeg.so.8.2.2 /usr/lib/x86_64-linux-gnu/libturbojpeg.so.0




