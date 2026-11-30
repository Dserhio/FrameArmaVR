#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11

#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <conio.h>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

static void printResult(const char* label, XrResult result) {
    std::cout << label << ": " << static_cast<int>(result) << "\n";
}

static bool hasExtension(const std::vector<XrExtensionProperties>& extensions,
                         const char* name) {
    for (const auto& extension : extensions) {
        if (std::strcmp(extension.extensionName, name) == 0) return true;
    }
    return false;
}

static void releaseD3D(ID3D11Device*& device, IDXGIAdapter1*& adapter,
                       IDXGIFactory1*& factory) {
    if (device) { device->Release(); device = nullptr; }
    if (adapter) { adapter->Release(); adapter = nullptr; }
    if (factory) { factory->Release(); factory = nullptr; }
}

static bool createRuntimeD3DDevice(const XrGraphicsRequirementsD3D11KHR& requirements,
                                   ID3D11Device** outDevice) {
    IDXGIFactory1* factory = nullptr;
    IDXGIAdapter1* adapter = nullptr;
    ID3D11Device* device = nullptr;

    HRESULT hr = CreateDXGIFactory1(__uuidof(IDXGIFactory1),
                                    reinterpret_cast<void**>(&factory));
    if (FAILED(hr)) {
        std::cout << "CreateDXGIFactory1 failed: 0x" << std::hex << hr << std::dec << "\n";
        return false;
    }

    bool adapterFound = false;
    for (UINT index = 0; factory->EnumAdapters1(index, &adapter) != DXGI_ERROR_NOT_FOUND; ++index) {
        DXGI_ADAPTER_DESC1 desc{};
        if (SUCCEEDED(adapter->GetDesc1(&desc)) &&
            desc.AdapterLuid.LowPart == requirements.adapterLuid.LowPart &&
            desc.AdapterLuid.HighPart == requirements.adapterLuid.HighPart) {
            adapterFound = true;
            break;
        }
        adapter->Release();
        adapter = nullptr;
    }

    if (!adapterFound) {
        std::cout << "The GPU adapter requested by the OpenXR runtime was not found.\n";
        releaseD3D(device, adapter, factory);
        return false;
    }

    const D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0
    };
    D3D_FEATURE_LEVEL obtained{};
    hr = D3D11CreateDevice(adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                           D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                           levels, static_cast<UINT>(std::size(levels)),
                           D3D11_SDK_VERSION, &device, &obtained, nullptr);
    if (hr == E_INVALIDARG) {
        // Some older runtimes reject the 11_1 entry on older Windows SDK/runtime combinations.
        const D3D_FEATURE_LEVEL fallbackLevels[] = {
            D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0
        };
        hr = D3D11CreateDevice(adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                               D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                               fallbackLevels, static_cast<UINT>(std::size(fallbackLevels)),
                               D3D11_SDK_VERSION, &device, &obtained, nullptr);
    }

    if (FAILED(hr) || obtained < requirements.minFeatureLevel) {
        std::cout << "D3D11CreateDevice failed or returned a feature level below the OpenXR minimum. HRESULT=0x"
                  << std::hex << hr << std::dec << "\n";
        releaseD3D(device, adapter, factory);
        return false;
    }

    std::cout << "D3D11 device ready. Feature level: 0x"
              << std::hex << static_cast<unsigned int>(obtained) << std::dec << "\n";
    *outDevice = device;
    device = nullptr;
    releaseD3D(device, adapter, factory);
    return true;
}

static void printPose(const char* handName, XrSpace space, XrSpace baseSpace,
                      XrTime displayTime) {
    XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
    const XrResult result = xrLocateSpace(space, baseSpace, displayTime, &location);
    if (XR_FAILED(result)) return;

    const bool positionValid =
        (location.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) != 0;
    const bool orientationValid =
        (location.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT) != 0;

    if (!positionValid || !orientationValid) {
        std::cout << handName << ": pose not currently tracked\n";
        return;
    }

    const auto& p = location.pose.position;
    const auto& q = location.pose.orientation;
    std::cout << handName << " position (m): "
              << p.x << ", " << p.y << ", " << p.z << "\n";
    std::cout << handName << " orientation quaternion (x,y,z,w): "
              << q.x << ", " << q.y << ", " << q.z << ", " << q.w << "\n";
}

int main() {
    std::cout << "FrameArmaVR live OpenXR tracking probe 0.2\n";
    std::cout << "This diagnostic starts an OpenXR session but does not render game graphics.\n\n";

    uint32_t extensionCount = 0;
    XrResult result = xrEnumerateInstanceExtensionProperties(nullptr, 0,
                                                               &extensionCount, nullptr);
    if (XR_FAILED(result)) {
        printResult("Enumerate OpenXR extensions", result);
        std::cout << "No usable OpenXR runtime/loader was found.\n";
        return 2;
    }

    std::vector<XrExtensionProperties> extensions(extensionCount);
    for (auto& extension : extensions) extension.type = XR_TYPE_EXTENSION_PROPERTIES;
    result = xrEnumerateInstanceExtensionProperties(nullptr, extensionCount,
                                                      &extensionCount, extensions.data());
    if (XR_FAILED(result)) {
        printResult("Read OpenXR extensions", result);
        return 3;
    }

    const bool d3d11Available = hasExtension(extensions, "XR_KHR_D3D11_enable");
    const bool frameProfileAvailable =
        hasExtension(extensions, "XR_VALVE_frame_controller_interaction");

    std::cout << "D3D11 OpenXR extension: " << (d3d11Available ? "available" : "NOT AVAILABLE") << "\n";
    std::cout << "Steam Frame controller profile extension: "
              << (frameProfileAvailable ? "available" : "not advertised by this runtime") << "\n";

    if (!d3d11Available) {
        std::cout << "The active OpenXR runtime does not expose D3D11 support; a session cannot be started by this probe.\n";
        return 4;
    }

    std::vector<const char*> enabledExtensions = {"XR_KHR_D3D11_enable"};
    if (frameProfileAvailable) {
        enabledExtensions.push_back("XR_VALVE_frame_controller_interaction");
    }

    XrInstanceCreateInfo instanceInfo{XR_TYPE_INSTANCE_CREATE_INFO};
    std::strcpy(instanceInfo.applicationInfo.applicationName, "FrameArmaVR Live Probe");
    instanceInfo.applicationInfo.applicationVersion = 2;
    std::strcpy(instanceInfo.applicationInfo.engineName, "FrameArmaVR");
    instanceInfo.applicationInfo.engineVersion = 2;
    instanceInfo.applicationInfo.apiVersion = XR_CURRENT_API_VERSION;
    instanceInfo.enabledExtensionCount = static_cast<uint32_t>(enabledExtensions.size());
    instanceInfo.enabledExtensionNames = enabledExtensions.data();

    XrInstance instance = XR_NULL_HANDLE;
    result = xrCreateInstance(&instanceInfo, &instance);
    if (XR_FAILED(result)) {
        printResult("xrCreateInstance", result);
        return 5;
    }

    XrInstanceProperties instanceProperties{XR_TYPE_INSTANCE_PROPERTIES};
    if (XR_SUCCEEDED(xrGetInstanceProperties(instance, &instanceProperties))) {
        std::cout << "OpenXR runtime: " << instanceProperties.runtimeName << "\n";
        std::cout << "Runtime version: "
                  << XR_VERSION_MAJOR(instanceProperties.runtimeVersion) << "."
                  << XR_VERSION_MINOR(instanceProperties.runtimeVersion) << "."
                  << XR_VERSION_PATCH(instanceProperties.runtimeVersion) << "\n";
    }

    XrSystemGetInfo systemInfo{XR_TYPE_SYSTEM_GET_INFO};
    systemInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId systemId = XR_NULL_SYSTEM_ID;
    result = xrGetSystem(instance, &systemInfo, &systemId);
    if (XR_FAILED(result)) {
        printResult("xrGetSystem(HMD)", result);
        std::cout << "No HMD system is currently available. Check SteamVR and the headset connection.\n";
        xrDestroyInstance(instance);
        return 6;
    }

    XrSystemProperties systemProperties{XR_TYPE_SYSTEM_PROPERTIES};
    result = xrGetSystemProperties(instance, systemId, &systemProperties);
    if (XR_SUCCEEDED(result)) {
        std::cout << "HMD system: " << systemProperties.systemName << "\n";
        std::cout << "Maximum swapchain size: "
                  << systemProperties.graphicsProperties.maxSwapchainImageWidth << " x "
                  << systemProperties.graphicsProperties.maxSwapchainImageHeight << "\n";
    }

    // OpenXR extension entry points must be loaded through xrGetInstanceProcAddr.
    PFN_xrVoidFunction graphicsRequirementsProc = nullptr;
    result = xrGetInstanceProcAddr(
        instance, "xrGetD3D11GraphicsRequirementsKHR", &graphicsRequirementsProc);
    if (XR_FAILED(result) || graphicsRequirementsProc == nullptr) {
        printResult("Load xrGetD3D11GraphicsRequirementsKHR", result);
        xrDestroyInstance(instance);
        return 7;
    }
    const auto getD3D11GraphicsRequirements =
        reinterpret_cast<PFN_xrGetD3D11GraphicsRequirementsKHR>(graphicsRequirementsProc);

    XrGraphicsRequirementsD3D11KHR graphicsRequirements{
        XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR
    };
    result = getD3D11GraphicsRequirements(instance, systemId, &graphicsRequirements);
    if (XR_FAILED(result)) {
        printResult("xrGetD3D11GraphicsRequirementsKHR", result);
        xrDestroyInstance(instance);
        return 7;
    }

    ID3D11Device* d3dDevice = nullptr;
    if (!createRuntimeD3DDevice(graphicsRequirements, &d3dDevice)) {
        xrDestroyInstance(instance);
        return 8;
    }

    XrGraphicsBindingD3D11KHR graphicsBinding{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR};
    graphicsBinding.device = d3dDevice;
    XrSessionCreateInfo sessionInfo{XR_TYPE_SESSION_CREATE_INFO};
    sessionInfo.next = &graphicsBinding;
    sessionInfo.systemId = systemId;

    XrSession session = XR_NULL_HANDLE;
    result = xrCreateSession(instance, &sessionInfo, &session);
    if (XR_FAILED(result)) {
        printResult("xrCreateSession(D3D11)", result);
        d3dDevice->Release();
        xrDestroyInstance(instance);
        return 9;
    }

    XrReferenceSpaceCreateInfo referenceInfo{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    referenceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    referenceInfo.poseInReferenceSpace.orientation.w = 1.0f;
    XrSpace localSpace = XR_NULL_HANDLE;
    result = xrCreateReferenceSpace(session, &referenceInfo, &localSpace);
    if (XR_FAILED(result)) {
        printResult("xrCreateReferenceSpace(LOCAL)", result);
        xrDestroySession(session);
        d3dDevice->Release();
        xrDestroyInstance(instance);
        return 10;
    }

    XrPath leftHandPath = XR_NULL_PATH;
    XrPath rightHandPath = XR_NULL_PATH;
    XrPath profilePath = XR_NULL_PATH;
    XrPath leftGripPath = XR_NULL_PATH;
    XrPath rightGripPath = XR_NULL_PATH;

    xrStringToPath(instance, "/user/hand/left", &leftHandPath);
    xrStringToPath(instance, "/user/hand/right", &rightHandPath);

    const char* profileString = frameProfileAvailable
        ? "/interaction_profiles/valve/frame_controller_valve"
        : "/interaction_profiles/khr/simple_controller";
    const char* leftGripString = "/user/hand/left/input/grip/pose";
    const char* rightGripString = "/user/hand/right/input/grip/pose";

    xrStringToPath(instance, profileString, &profilePath);
    xrStringToPath(instance, leftGripString, &leftGripPath);
    xrStringToPath(instance, rightGripString, &rightGripPath);

    XrActionSetCreateInfo actionSetInfo{XR_TYPE_ACTION_SET_CREATE_INFO};
    std::strcpy(actionSetInfo.actionSetName, "framearma_tracking");
    std::strcpy(actionSetInfo.localizedActionSetName, "FrameArmaVR Tracking");
    actionSetInfo.priority = 0;
    XrActionSet actionSet = XR_NULL_HANDLE;
    result = xrCreateActionSet(instance, &actionSetInfo, &actionSet);
    if (XR_FAILED(result)) {
        printResult("xrCreateActionSet", result);
        xrDestroySpace(localSpace); xrDestroySession(session);
        d3dDevice->Release(); xrDestroyInstance(instance);
        return 11;
    }

    const XrPath handPaths[] = {leftHandPath, rightHandPath};
    XrActionCreateInfo actionInfo{XR_TYPE_ACTION_CREATE_INFO};
    actionInfo.actionType = XR_ACTION_TYPE_POSE_INPUT;
    std::strcpy(actionInfo.actionName, "hand_grip_pose");
    std::strcpy(actionInfo.localizedActionName, "Hand Grip Pose");
    actionInfo.countSubactionPaths = 2;
    actionInfo.subactionPaths = handPaths;
    XrAction gripAction = XR_NULL_HANDLE;
    result = xrCreateAction(actionSet, &actionInfo, &gripAction);
    if (XR_FAILED(result)) {
        printResult("xrCreateAction(grip pose)", result);
        xrDestroyActionSet(actionSet); xrDestroySpace(localSpace);
        xrDestroySession(session); d3dDevice->Release(); xrDestroyInstance(instance);
        return 12;
    }

    XrActionSuggestedBinding suggestedBindings[] = {
        {gripAction, leftGripPath}, {gripAction, rightGripPath}
    };
    XrInteractionProfileSuggestedBinding suggestedProfile{
        XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING
    };
    suggestedProfile.interactionProfile = profilePath;
    suggestedProfile.countSuggestedBindings = 2;
    suggestedProfile.suggestedBindings = suggestedBindings;
    result = xrSuggestInteractionProfileBindings(instance, &suggestedProfile);
    if (XR_FAILED(result)) {
        printResult("Suggest controller grip bindings", result);
        std::cout << "The runtime rejected the selected controller profile; pose tracking may be unavailable.\n";
    } else {
        std::cout << "Controller grip pose bindings submitted for: " << profileString << "\n";
    }

    XrSessionActionSetsAttachInfo attachInfo{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    attachInfo.countActionSets = 1;
    attachInfo.actionSets = &actionSet;
    result = xrAttachSessionActionSets(session, &attachInfo);
    if (XR_FAILED(result)) {
        printResult("xrAttachSessionActionSets", result);
        xrDestroyAction(gripAction); xrDestroyActionSet(actionSet);
        xrDestroySpace(localSpace); xrDestroySession(session);
        d3dDevice->Release(); xrDestroyInstance(instance);
        return 13;
    }

    XrActionSpaceCreateInfo leftSpaceInfo{XR_TYPE_ACTION_SPACE_CREATE_INFO};
    leftSpaceInfo.action = gripAction;
    leftSpaceInfo.subactionPath = leftHandPath;
    leftSpaceInfo.poseInActionSpace.orientation.w = 1.0f;
    XrSpace leftGripSpace = XR_NULL_HANDLE;
    result = xrCreateActionSpace(session, &leftSpaceInfo, &leftGripSpace);

    XrActionSpaceCreateInfo rightSpaceInfo{XR_TYPE_ACTION_SPACE_CREATE_INFO};
    rightSpaceInfo.action = gripAction;
    rightSpaceInfo.subactionPath = rightHandPath;
    rightSpaceInfo.poseInActionSpace.orientation.w = 1.0f;
    XrSpace rightGripSpace = XR_NULL_HANDLE;
    if (XR_SUCCEEDED(result)) result = xrCreateActionSpace(session, &rightSpaceInfo, &rightGripSpace);

    if (XR_FAILED(result)) {
        printResult("Create controller action spaces", result);
        if (leftGripSpace != XR_NULL_HANDLE) xrDestroySpace(leftGripSpace);
        xrDestroyAction(gripAction); xrDestroyActionSet(actionSet);
        xrDestroySpace(localSpace); xrDestroySession(session);
        d3dDevice->Release(); xrDestroyInstance(instance);
        return 14;
    }

    std::cout << "\nOpenXR session created. Put on the headset and wake both controllers.\n";
    std::cout << "When the runtime starts the session, live controller positions will appear below.\n";
    std::cout << "Press ENTER in this window to stop the test.\n\n";

    bool sessionRunning = false;
    bool exitRequested = false;
    uint64_t frameNumber = 0;

    while (!exitRequested) {
        XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
        while (xrPollEvent(instance, &event) == XR_SUCCESS) {
            if (event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                const auto* stateEvent =
                    reinterpret_cast<const XrEventDataSessionStateChanged*>(&event);
                if (stateEvent->session != session) {
                    event = {XR_TYPE_EVENT_DATA_BUFFER};
                    continue;
                }
                std::cout << "Session state: " << static_cast<int>(stateEvent->state) << "\n";
                if (stateEvent->state == XR_SESSION_STATE_READY && !sessionRunning) {
                    XrSessionBeginInfo beginInfo{XR_TYPE_SESSION_BEGIN_INFO};
                    beginInfo.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                    const XrResult beginResult = xrBeginSession(session, &beginInfo);
                    printResult("xrBeginSession", beginResult);
                    sessionRunning = XR_SUCCEEDED(beginResult);
                } else if (stateEvent->state == XR_SESSION_STATE_STOPPING && sessionRunning) {
                    xrEndSession(session);
                    sessionRunning = false;
                } else if (stateEvent->state == XR_SESSION_STATE_EXITING ||
                           stateEvent->state == XR_SESSION_STATE_LOSS_PENDING) {
                    exitRequested = true;
                }
            }
            event = {XR_TYPE_EVENT_DATA_BUFFER};
        }

        if (_kbhit()) {
            const int key = _getch();
            if (key == '\r' || key == '\n') exitRequested = true;
        }

        if (!sessionRunning || exitRequested) {
            Sleep(10);
            continue;
        }

        XrFrameWaitInfo waitInfo{XR_TYPE_FRAME_WAIT_INFO};
        XrFrameState frameState{XR_TYPE_FRAME_STATE};
        result = xrWaitFrame(session, &waitInfo, &frameState);
        if (XR_FAILED(result)) {
            printResult("xrWaitFrame", result);
            break;
        }

        XrFrameBeginInfo beginFrameInfo{XR_TYPE_FRAME_BEGIN_INFO};
        result = xrBeginFrame(session, &beginFrameInfo);
        if (XR_FAILED(result)) {
            printResult("xrBeginFrame", result);
            break;
        }

        XrActiveActionSet activeSet{actionSet, XR_NULL_PATH};
        XrActionsSyncInfo syncInfo{XR_TYPE_ACTIONS_SYNC_INFO};
        syncInfo.countActiveActionSets = 1;
        syncInfo.activeActionSets = &activeSet;
        const XrResult syncResult = xrSyncActions(session, &syncInfo);

        if (XR_SUCCEEDED(syncResult)) {
            XrActionStateGetInfo leftStateInfo{XR_TYPE_ACTION_STATE_GET_INFO};
            leftStateInfo.action = gripAction;
            leftStateInfo.subactionPath = leftHandPath;
            XrActionStatePose leftState{XR_TYPE_ACTION_STATE_POSE};
            xrGetActionStatePose(session, &leftStateInfo, &leftState);

            XrActionStateGetInfo rightStateInfo{XR_TYPE_ACTION_STATE_GET_INFO};
            rightStateInfo.action = gripAction;
            rightStateInfo.subactionPath = rightHandPath;
            XrActionStatePose rightState{XR_TYPE_ACTION_STATE_POSE};
            xrGetActionStatePose(session, &rightStateInfo, &rightState);

            if ((frameNumber % 30) == 0) {
                std::cout << "--- tracking sample " << frameNumber << " ---\n";
                if (leftState.isActive) printPose("LEFT grip", leftGripSpace, localSpace, frameState.predictedDisplayTime);
                else std::cout << "LEFT grip: inactive / not bound\n";
                if (rightState.isActive) printPose("RIGHT grip", rightGripSpace, localSpace, frameState.predictedDisplayTime);
                else std::cout << "RIGHT grip: inactive / not bound\n";
            }
        } else {
            printResult("xrSyncActions", syncResult);
        }

        XrFrameEndInfo endInfo{XR_TYPE_FRAME_END_INFO};
        endInfo.displayTime = frameState.predictedDisplayTime;
        endInfo.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        endInfo.layerCount = 0;
        endInfo.layers = nullptr;
        const XrResult endResult = xrEndFrame(session, &endInfo);
        if (XR_FAILED(endResult)) {
            printResult("xrEndFrame", endResult);
            break;
        }
        ++frameNumber;
    }

    if (sessionRunning) xrEndSession(session);
    xrDestroySpace(rightGripSpace);
    xrDestroySpace(leftGripSpace);
    xrDestroyAction(gripAction);
    xrDestroyActionSet(actionSet);
    xrDestroySpace(localSpace);
    xrDestroySession(session);
    d3dDevice->Release();
    xrDestroyInstance(instance);

    std::cout << "\nTracking test stopped. No game files were changed.\n";
    return 0;
}