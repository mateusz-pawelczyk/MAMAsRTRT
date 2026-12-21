//*********************************************************
//
// Copyright (c) Microsoft. All rights reserved.
// This code is licensed under the MIT License (MIT).
// THIS CODE IS PROVIDED *AS IS* WITHOUT WARRANTY OF
// ANY KIND, EITHER EXPRESS OR IMPLIED, INCLUDING ANY
// IMPLIED WARRANTIES OF FITNESS FOR A PARTICULAR
// PURPOSE, MERCHANTABILITY, OR NON-INFRINGEMENT.
//
//*********************************************************

#include "stdafx.h"

#include "Win32Application.h"

HWND Win32Application::m_hwnd = nullptr;

// Set once real raw mouse input arrives; from then on WM_MOUSEMOVE is only
// used to keep the hidden cursor centered, not for looking around.
static bool s_rawMouseActive = false;

int Win32Application::Run(DXSample *pSample, HINSTANCE hInstance,
                          int nCmdShow) {
  // Parse the command line parameters
  int argc;
  LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  pSample->ParseCommandLineArgs(argv, argc);
  LocalFree(argv);

  // Initialize the window class.
  WNDCLASSEX windowClass = {0};
  windowClass.cbSize = sizeof(WNDCLASSEX);
  windowClass.style = CS_HREDRAW | CS_VREDRAW;
  windowClass.lpfnWndProc = WindowProc;
  windowClass.hInstance = hInstance;
  windowClass.hCursor = LoadCursor(NULL, IDC_ARROW);
  windowClass.lpszClassName = L"DXSampleClass";
  RegisterClassEx(&windowClass);

  RECT windowRect = {0, 0, static_cast<LONG>(pSample->GetWidth()),
                     static_cast<LONG>(pSample->GetHeight())};
  AdjustWindowRect(&windowRect, WS_OVERLAPPEDWINDOW, FALSE);

  // Create the window and store a handle to it.
  m_hwnd = CreateWindow(windowClass.lpszClassName, pSample->GetTitle(),
                        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                        windowRect.right - windowRect.left,
                        windowRect.bottom - windowRect.top,
                        nullptr, // We have no parent window.
                        nullptr, // We aren't using menus.
                        hInstance, pSample);

  // Raw mouse input: unaccelerated, sub-pixel precise counts for looking around
  RAWINPUTDEVICE mouse = {};
  mouse.usUsagePage = 0x01; // generic desktop
  mouse.usUsage = 0x02;     // mouse
  mouse.hwndTarget = m_hwnd;
  RegisterRawInputDevices(&mouse, 1, sizeof(mouse));

  // Initialize the sample. OnInit is defined in each child-implementation of
  // DXSample.
  pSample->OnInit();

  ShowWindow(m_hwnd, nCmdShow);

  // Hidden benchmark windows receive no WM_PAINT on some drivers.
  const bool scripted = wcsstr(GetCommandLineW(),L"--kerr-bench") ||
                        wcsstr(GetCommandLineW(),L"--kerr-selftest");
  // Main sample loop.
  MSG msg = {};
  while (msg.message != WM_QUIT) {
    // Process any messages in the queue.
    if (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
      TranslateMessage(&msg);
      DispatchMessage(&msg);
    } else if (scripted) {
      pSample->OnUpdate();
      pSample->OnRender();
    }
  }

  pSample->OnDestroy();

  // Return this part of the WM_QUIT message to Windows.
  return static_cast<char>(msg.wParam);
}

// Main message handler for the sample.
LRESULT CALLBACK Win32Application::WindowProc(HWND hWnd, UINT message,
                                              WPARAM wParam, LPARAM lParam) {
  DXSample *pSample =
      reinterpret_cast<DXSample *>(GetWindowLongPtr(hWnd, GWLP_USERDATA));

  switch (message) {
  case WM_CREATE: {
    // Save the DXSample* passed in to CreateWindow.
    LPCREATESTRUCT pCreateStruct = reinterpret_cast<LPCREATESTRUCT>(lParam);
    SetWindowLongPtr(hWnd, GWLP_USERDATA,
                     reinterpret_cast<LONG_PTR>(pCreateStruct->lpCreateParams));
  }
    return 0;

  case WM_KEYDOWN:
    if (pSample) {
		pSample->OnKeyDown(static_cast<UINT8>(wParam));

    }
    if (static_cast<UINT8>(wParam) == VK_ESCAPE)
      PostQuitMessage(0);
    return 0;
  case WM_INPUT:
    if (pSample && GetForegroundWindow() == hWnd) {
      RAWINPUT raw = {};
      UINT size = sizeof(raw);
      if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, &raw, &size,
                          sizeof(RAWINPUTHEADER)) != static_cast<UINT>(-1) &&
          raw.header.dwType == RIM_TYPEMOUSE &&
          !(raw.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
        LONG dx = raw.data.mouse.lLastX, dy = raw.data.mouse.lLastY;
        if (dx != 0 || dy != 0) {
          s_rawMouseActive = true;
          pSample->OnMouseMove(static_cast<int>(dx), static_cast<int>(-dy));
        }
      }
    }
    break; // DefWindowProc must see WM_INPUT for cleanup

  case WM_MOUSEWHEEL:
    if (pSample)
      pSample->OnMouseWheel(GET_WHEEL_DELTA_WPARAM(wParam));
    return 0;

  case WM_KILLFOCUS:
    if (pSample)
      pSample->OnFocusLost();
    break;

  case WM_KEYUP:
    if (pSample) {
      pSample->OnKeyUp(static_cast<UINT8>(wParam));
    }
    return 0;
  case WM_PAINT:
    if (pSample) {
      pSample->OnUpdate();
      pSample->OnRender();
    }
    return 0;

  case WM_DESTROY:
    PostQuitMessage(0);
    return 0;
  case WM_LBUTTONDOWN:
  case WM_RBUTTONDOWN:
  case WM_MBUTTONDOWN:
    if (pSample) {
      pSample->OnButtonDown(static_cast<UINT32>(lParam));
    }
    return 0;
  case WM_MOUSEMOVE:
    if (pSample && GetForegroundWindow() == hWnd) {
      
	  POINT pt;
	  RECT clientRect;
	  ShowCursor(FALSE); // Hides the cursor

	  GetClientRect(hWnd, &clientRect); // Get the client area dimensions

	  pt.x = clientRect.left  +(clientRect.right - clientRect.left) / 2;
	  pt.y = clientRect.top+ (clientRect.bottom - clientRect.top) / 2;

	  //ScreenToClient(hWnd, &pt);
	  int xPos = LOWORD(lParam);
	  int yPos = HIWORD(lParam);
	  // Calculate the change in position since the last recorded position
	  int deltaX = xPos - pt.x;
	  int deltaY = yPos - pt.y;

	  ClientToScreen(hWnd, &pt);
	  SetCursorPos(pt.x, pt.y);

	  // Fallback when no raw input is available (e.g. remote desktop)
	  if (!s_rawMouseActive && (abs(deltaX) > 0 || abs(deltaY) > 0))
		pSample->OnMouseMove(deltaX, -deltaY);


    }
    return 0;
  }

  // Handle any messages the switch statement didn't.
  return DefWindowProc(hWnd, message, wParam, lParam);
}
