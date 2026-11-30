#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <iostream>
#include <string>
#include <vector>

static void printResult(const char* label, XrResult result) {
    std::cout << label << ": " << static_cast<int>(result) << "\n";
}

int main() {
    std::cout << "FrameArma VR OpenXR probe 0.1\n";
    std::cout << "Checking the active Windows OpenXR runtime...\n";

    uint32_t extensionCount = 0;
    XrResult r = xrEnumerateInstanceExtensionProperties(
        nullptr, 0, &extensionCount, nullptr);
    if (XR_FAILED(r)) {
        printResult("xrEnumerateInstanceExtensionProperties", r);
        std::cout << "No usable OpenXR runtime/loader was found.\n";
        return 2;
    }

    std::vector<XrExtensionProperties> extensions(extensionCount);
    for (auto& e : extensions) e.type = XR_TYPE_EXTENSION_PROPERTIES;
    r = xrEnumerateInstanceExtensionProperties(
        nullptr, extensionCount, &extensionCount, extensions.data());
    if (XR_FAILED(r)) {
        printResult("extension enumeration", r);
        return 3;
    }

    std::cout << "Runtime extensions found: " << extensionCount << "\n";
    XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
    strcpy_s(ci.applicationInfo.applicationName, "FrameArmaVR Probe");
    ci.applicationInfo.applicationVersion = 1;
    strcpy_s(ci.applicationInfo.engineName, "FrameArmaVR");
    ci.applicationInfo.engineVersion = 1;
    ci.applicationInfo.apiVersion = XR_CURRENT_API_VERSION;

    XrInstance instance = XR_NULL_HANDLE;
    r = xrCreateInstance(&ci, &instance);
    if (XR_FAILED(r)) {
        printResult("xrCreateInstance", r);
        std::cout << "The runtime was found, but instance creation failed.\n";
        return 4;
    }

    XrInstanceProperties props{XR_TYPE_INSTANCE_PROPERTIES};
    r = xrGetInstanceProperties(instance, &props);
    if (XR_SUCCEEDED(r)) {
        std::cout << "Runtime: " << props.runtimeName << "\n";
        std::cout << "Runtime version: "
                  << XR_VERSION_MAJOR(props.runtimeVersion) << "."
                  << XR_VERSION_MINOR(props.runtimeVersion) << "."
                  << XR_VERSION_PATCH(props.runtimeVersion) << "\n";
    }

    XrSystemGetInfo si{XR_TYPE_SYSTEM_GET_INFO};
    si.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId systemId = XR_NULL_SYSTEM_ID;
    r = xrGetSystem(instance, &si, &systemId);
    printResult("xrGetSystem(HMD)", r);

    if (XR_SUCCEEDED(r)) {
        XrSystemProperties sp{XR_TYPE_SYSTEM_PROPERTIES};
        XrResult pr = xrGetSystemProperties(instance, systemId, &sp);
        if (XR_SUCCEEDED(pr)) {
            std::cout << "HMD system: " << sp.systemName << "\n";
            std::cout << "Max swapchain width: "
                      << sp.graphicsProperties.maxSwapchainImageWidth << "\n";
            std::cout << "Max swapchain height: "
                      << sp.graphicsProperties.maxSwapchainImageHeight << "\n";
            std::cout << "Max layers: "
                      << sp.graphicsProperties.maxLayerCount << "\n";
        }
    } else {
        std::cout << "Runtime is present, but no HMD system is currently available.\n";
    }

    xrDestroyInstance(instance);
    std::cout << "\nProbe finished. This test does not start VR rendering or read controllers.\n";
    return XR_SUCCEEDED(r) ? 0 : 5;
}
