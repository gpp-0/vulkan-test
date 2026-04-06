pushd $PSScriptRoot
& "${env:VULKAN_SDK}\Bin\slangc.exe" shader.slang -target spirv -profile spirv_1_4 -emit-spirv-directly -fvk-use-entrypoint-name -entry vertMain -entry fragMain -o shader.spv
popd