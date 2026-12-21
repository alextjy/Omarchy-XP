# Only source files are shipped. Keep the expanded tree in the build cache.
set(bundle "${CMAKE_CURRENT_SOURCE_DIR}/sources.tar.xz")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${bundle}")
file(SHA256 "${bundle}" digest)
set(src "${CMAKE_CURRENT_BINARY_DIR}/src")
if(NOT EXISTS "${src}/${digest}")
    file(REMOVE_RECURSE "${src}")
    file(ARCHIVE_EXTRACT INPUT "${bundle}" DESTINATION "${src}")
    # The reproducible tarball uses epoch timestamps. Invalidate old objects
    # when a source release changes in an existing installation's build tree.
    file(GLOB_RECURSE extracted "${src}/*")
    file(TOUCH_NOCREATE ${extracted})
    file(TOUCH "${src}/${digest}")
endif()

set(CMAKE_AUTOMOC OFF)
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(BUILD_SHARED_LIBS OFF)
set(BUILD_TESTING OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

foreach(option NLS DOC TOOL_XZ TOOL_XZDEC TOOL_LZMADEC TOOL_LZMAINFO TOOL_SCRIPTS)
    set(XZ_${option} OFF)
endforeach()
add_subdirectory("${src}/xz" xz EXCLUDE_FROM_ALL)

file(GLOB filters
    "${src}/zlib/*.c" "${src}/lz4/lib/*.c"
    "${src}/zstd/lib/common/*.c" "${src}/zstd/lib/compress/*.c" "${src}/zstd/lib/decompress/*.c")
add_library(filters STATIC ${filters})
set(bz "${src}/bzip2")
target_sources(filters PRIVATE
    ${bz}/blocksort.c ${bz}/compress.c ${bz}/crctable.c ${bz}/decompress.c
    ${bz}/huffman.c ${bz}/randtable.c ${bz}/bzlib.c)
target_compile_definitions(filters PRIVATE HAVE_UNISTD_H ZSTD_DISABLE_ASM)
target_include_directories(filters PUBLIC "${src}/zlib" "${bz}" "${src}/lz4/lib" "${src}/zstd/lib")

# Bypass system codec detection. These are the capabilities of the bundled
# sources, including every filter registered by the archive reader/writer.
foreach(option TAR CPIO CAT UNZIP TEST INSTALL WERROR ACL LIBB2 MD LIBXML2 EXPAT BSDXML
               PCREPOSIX PCRE2POSIX LZ4 ZSTD LZMA ZLIB BZip2)
    set(ENABLE_${option} OFF)
endforeach()
foreach(feature LIBZ ZLIB_H LIBBZ2 BZLIB_H LIBLZ4 LZ4_H LZ4HC_H LIBLZMA LZMA_H
                LZMA_STREAM_ENCODER_MT LIBZSTD ZSTD_H ZSTD_compressStream ZSTD_minCLevel)
    set(HAVE_${feature} 1)
endforeach()
add_subdirectory("${src}/libarchive" libarchive EXCLUDE_FROM_ALL)
target_link_libraries(archive_static filters liblzma)

# Format7zF with ZIP, 7z, read-only RAR and SquashFS for AppImages. The unRAR terms
# prohibit using the RAR decoder to develop a RAR-compatible archiver.
set(seven "${src}/7zip")
add_library(seven STATIC)
function(seven_sources folder suffix)
    foreach(stem IN LISTS ARGN)
        target_sources(seven PRIVATE "${seven}/${folder}/${stem}.${suffix}")
    endforeach()
endfunction()
seven_sources(C c
    7zBuf2 7zCrc 7zCrcOpt 7zStream Aes AesOpt Alloc Bcj2 Bcj2Enc Blake2s Bra Bra86 BraIA64
    BwtSort CpuArch Delta HuffEnc LzFind LzFindMt LzFindOpt Lzma2Dec Lzma2DecMt Lzma2Enc
    LzmaDec LzmaEnc Md5 MtCoder MtDec Ppmd7 Ppmd7Dec Ppmd7aDec Ppmd7Enc Ppmd8 Ppmd8Dec
    Ppmd8Enc Sha1 Sha1Opt Sha256 Sha256Opt Sha3 Sha512 Sha512Opt Sort SwapBytes Threads
    Xxh64 Xz XzDec XzEnc XzIn XzCrc64 XzCrc64Opt ZstdDec)
seven_sources(CPP/Common cpp
    CRC CrcReg DynLimBuf IntToString LzFindPrepare Md5Reg MyMap MyString MyVector MyWindows
    NewHandler Sha1Prepare Sha1Reg Sha256Prepare Sha256Reg Sha3Reg Sha512Prepare Sha512Reg
    StringConvert StringToInt UTFConvert Wildcard Xxh64Reg XzCrc64Init XzCrc64Reg)
seven_sources(CPP/Windows cpp
    Synchronization FileDir FileFind FileIO FileName PropVariant PropVariantConv PropVariantUtils System TimeUtils)
seven_sources(CPP/7zip/Common cpp
    MemBlocks OutMemStream ProgressMt StreamBinder VirtThread CreateCoder CWrappers InBuffer InOutTempBuffer
    FilterCoder LimitedStreams LockedStream MethodId MethodProps OffsetStream OutBuffer ProgressUtils
    PropId StreamObjects StreamUtils UniqBlocks)
seven_sources(CPP/7zip/Archive cpp ArchiveExports DllExports2 DeflateProps SquashfsHandler)
seven_sources(CPP/7zip/Archive/Common cpp
    CoderMixer2 DummyOutStream FindSignature InStreamWithCRC ItemNameUtils MultiStream
    OutStreamWithCRC OutStreamWithSha1 HandlerOut ParseProperties)
seven_sources(CPP/7zip/Archive/7z cpp
    7zCompressionMode 7zDecode 7zEncode 7zExtract 7zFolderInStream 7zHandler 7zHandlerOut
    7zHeader 7zIn 7zOut 7zProperties 7zSpecStream 7zUpdate 7zRegister)
seven_sources(CPP/7zip/Archive/Rar cpp RarHandler Rar5Handler)
seven_sources(CPP/7zip/Archive/Zip cpp
    ZipAddCommon ZipHandler ZipHandlerOut ZipIn ZipItem ZipOut ZipUpdate ZipRegister)
seven_sources(CPP/7zip/Compress cpp
    CodecExports Bcj2Coder Bcj2Register BcjCoder BcjRegister BitlDecoder BranchMisc BranchRegister
    ByteSwap BZip2Crc BZip2Decoder BZip2Encoder BZip2Register CopyCoder CopyRegister Deflate64Register
    DeflateDecoder DeflateEncoder DeflateRegister DeltaFilter Lzma2Decoder Lzma2Encoder Lzma2Register
    LzmaDecoder LzmaEncoder LzmaRegister LzOutWindow PpmdDecoder PpmdEncoder PpmdRegister ZstdDecoder
    Rar1Decoder Rar2Decoder Rar3Decoder Rar3Vm Rar5Decoder RarCodecsRegister
    LzfseDecoder ImplodeDecoder PpmdZip ShrinkDecoder XzDecoder XzEncoder ZlibDecoder)
seven_sources(CPP/7zip/Crypto cpp
    7zAes 7zAesRegister HmacSha1 HmacSha256 MyAes MyAesReg Pbkdf2HmacSha1 RandGen
    Rar20Crypto Rar5Aes RarAes WzAes ZipCrypto ZipStrong)
target_compile_definitions(seven PRIVATE _REENTRANT _FILE_OFFSET_BITS=64 _LARGEFILE_SOURCE)
target_include_directories(seven SYSTEM INTERFACE "${seven}/CPP")
