#include "vk_util.hpp"
#include <iostream>
#include <minwindef.h>
#include <print>
#include <windows.h>
#include <winuser.h>

LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam,
                            LPARAM lParam) {
  switch (uMsg) {
  case WM_CLOSE:
    PostQuitMessage(0);
    return 0;
  case WM_KEYDOWN:
    if (wParam == VK_ESCAPE) {
      PostQuitMessage(0);
    }
    return 0;
  case WM_LBUTTONDOWN:
    std::println("Left mouse button pressed");
    return 0;
  case WM_MOUSEMOVE:
    // std::cout << "Mouse position: " << LOWORD(lParam) << ", " <<
    // HIWORD(lParam)
    //           << std::endl;
    return 0;
  case WM_SIZE:
    framebufferResizeCallback(vkContext, LOWORD(lParam), HIWORD(lParam));
    return 0;
  default:
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
  }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR pCmdLine,
                   int nCmdShow) {
  WNDCLASSEX wc{};
  wc.cbSize = sizeof(WNDCLASSEX);
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = WindowProc;
  wc.hInstance = hInstance;
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.lpszClassName = "VulkanWindowClass";
  RegisterClassEx(&wc);

  HWND hwnd = CreateWindowEx(0, "VulkanWindowClass", "Escher",
                             WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                             800, 600, NULL, NULL, hInstance, NULL);

  if (!hwnd) {
    std::println(std::cerr, "Failed to create window");
    return -1;
  }
  ShowWindow(hwnd, nCmdShow);
  vkContext.hInstance = hInstance;
  vkContext.hwnd = hwnd;

  initialize(vkContext);
  loop(vkContext);
  cleanup(vkContext);

  return 0;
}