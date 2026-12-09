

rm -r ./bin/
mkdir ./bin/

./compile_shaders.sh data/shaders

# Metal Debugging Options 
export MTL_DEBUG_LAYER=1

# Molten VK Options
export MVK_CONFIG_USE_METAL_ARGUMENT_BUFFERS=1
export MVK_CONFIG_LOG_LEVEL=3
export MVK_CONFIG_LOG_SHADER_CONVERSION=1
export MVK_CONFIG_LOG_METAL_SHADER_COMPILE=1
export MVK_DEBUG=1

mac_backend="vk_molten"
fixed_precision=0
scene_path=""

while [[ $# -gt 0 ]]; do
    case $1 in
        -fixed_precision)
            fixed_precision=1
            shift
            ;;
        -mb|--mac_backend)
            mac_backend="$2"
            shift 2
            ;;
        -s|--scene)
            if [[ $# -lt 2 ]]; then
                echo "Missing value for $1"
                echo "Usage: $0 [-fixed_precision] [-mb|--mac_backend <metal|vk_molten|vk_kosmic>] [-s|--scene <path|name>]"
                exit 1
            fi
            scene_path="$2"
            shift 2
            ;;
        *)
            echo "Unknown option: $1"
            echo "Usage: $0 [-fixed_precision] [-mb|--mac_backend <metal|vk_molten|vk_kosmic>] [-s|--scene <path|name>]"
            exit 1
            ;;
    esac
done

if [ -n "$scene_path" ] && [ ! -f "$scene_path" ] && [ -f "data/scenes/${scene_path}.scene" ]; then
    scene_path="data/scenes/${scene_path}.scene"
fi

case $mac_backend in
    metal|mtl)
		mac_backend="metal"
        render_backend_define=GPU_IMPLEMENTATION_METAL
        ;;
    vk_molten)
        render_backend_define=GPU_IMPLEMENTATION_VULKAN
		mac_vulkan_backend_define=MAC_VULKAN_BACKEND_MOLTEN
        vulkan_lib="libvulkan.dylib"
        portability_define="-DVK_NEEDS_PORTABILITY_EXTENSIONS"
        ;;
    vk_kosmic|vulkan|vk)
        render_backend_define=GPU_IMPLEMENTATION_VULKAN
		mac_vulkan_backend_define=MAC_VULKAN_BACKEND_KOSMIC
        vulkan_lib="libvulkan.dylib"
        ;;
    *)
        echo "Invalid mac_backend: $mac_backend"
        echo "Valid options: metal, vk_molten, vk_kosmic"
        exit 1
        ;;
esac

if [ "$mac_backend" = "vk_kosmic" ]; then
    export VK_DRIVER_FILES=/usr/local/share/vulkan/icd.d/libkosmickrisp_icd.json
    export VK_ICD_FILENAMES=/usr/local/share/vulkan/icd.d/libkosmickrisp_icd.json
	#export MESA_DEBUG=1
	#export MESA_KK_DEBUG=msl
	#export MESA_LOG_FILE=bin/mesa_log.txt
fi

#export VK_LOADER_DEBUG=all

unameOut="$(uname -s)"
case "${unameOut}" in
    Linux*)     machine=Linux;;
    Darwin*)    machine=Mac;;
    CYGWIN*)    machine=Cygwin;;
    MINGW*)     machine=MinGW;;
    MSYS_NT*)   machine=Git;;
    *)          machine="UNKNOWN:${unameOut}"
esac
echo ${machine}

# Set C Standard
C_GAME_C_STD=c11

optim_define=O3

if [ $machine = Mac ]; then

	#Build and Run for Mac
	if [ -n "$vulkan_lib" ]; then
	    cp /usr/local/lib/$vulkan_lib ./bin/
	    vulkan_link="./bin/$vulkan_lib"
	fi
	
	if [ "$mac_backend" = "metal" ]; then
		clang -ObjC -g ./src/main.c \
			-o bin/game \
			-DUSE_FIXED_PRECISION="$fixed_precision" \
			-std=$C_GAME_C_STD \
			-I /usr/local/include/vulkan \
			-I ./src/ \
			-framework Cocoa \
			-framework Metal \
			-framework MetalKit \
			-framework Quartz \
			-rpath /usr/local/lib \
            -$optim_define \
			-D $render_backend_define
	else
		clang -ObjC -g ./src/main.c \
			$vulkan_link \
			-o bin/game \
			-DUSE_FIXED_PRECISION="$fixed_precision" \
			-std=$C_GAME_C_STD \
			-I /usr/local/include/vulkan \
			-I ./src/ \
			-framework Cocoa \
			-framework Metal \
			-framework MetalKit \
			-framework Quartz \
			-rpath /usr/local/lib \
            -$optim_define \
			-D $render_backend_define \
			-D $mac_vulkan_backend_define \
			$portability_define
	fi

	if [ -n "$scene_path" ]; then
		./bin/game "$scene_path"
	else
		./bin/game
	fi

elif [ $machine = MinGW ]; then

	#Build and Run for Windows
	clang -g -gcodeview src/main.c \
		-o ./bin/game.exe \
		-DUSE_FIXED_PRECISION="$fixed_precision" \
		-std=$C_GAME_C_STD \
		-l user32.lib ${VULKAN_SDK}/Lib/vulkan-1.lib \
		-I ${VULKAN_SDK}/Include \
		-I src \
        -$optim_define \
		-D $render_backend_define

	if [ -n "$scene_path" ]; then
		./bin/game.exe "$scene_path"
	else
		./bin/game.exe
	fi
fi

