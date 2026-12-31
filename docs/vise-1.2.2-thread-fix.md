# VISE 1.2.2 启动兼容补丁

在 Windows 上，VISE 1.2.2 有时会在启动时遇到正在退出的线程。枚举仍能看到该线程，但暂停会失败，导致这一轮的暂停菜单或手机挂钩无法安装。SuperPowers 联动的 PEO 设置页和手机里的「紧急呼叫」因此可能缺失。

补丁会在失败后先恢复已暂停的线程、释放补丁锁，再等待 1、4、12 毫秒分三次重新枚举。每次保留原有挂钩安全检查。该补丁应应用到 VISE 源码并重编核心，发布文件仅包含源码差异与说明。

## 来源、修改与再分发

- 上游是 [letilav0/VISE v1.2.2](https://github.com/letilav0/VISE/tree/f7af7c8d46e415b46e5e8013a2dcfb96a3d71090)，由 letilav0 及 VISE 贡献者开发，采用 MIT 许可证。
- 感谢 [rip-hunter777 的问题报告 #685](https://github.com/letilav0/VISE/issues/685)，其中定位了 Windows 线程退出的竞态，并提出等待线程结束的方案。本补丁采用释放锁后重新枚举的实现，改动见下方。
- 分发 VISE 源码、包含原代码片段的补丁或自编译 DLL 时，请随包保留 VISE 原始版权声明及完整 MIT 许可声明。署名或项目链接不能替代许可证。整包分发还需要分别核对包内其他组件的许可证。
- PEO 由 [Frost-Flash/PoliceEcologyOptimize](https://github.com/Frost-Flash/PoliceEcologyOptimize) 提供。此补丁不包含 PEO 源码或二进制。引用其他项目时，记录作者、来源、版本和修改范围，并按各自许可证保留声明。

## 验证

原版在本机线程退出压力测试中失败 142/180 次。补丁版通过 900 次压力测试及 20 次 VISE 挂钩回归测试。一次正式版实机启动中，「警察生态优化」和「紧急呼叫」均在同一轮注册。尚未验证长期稳定性。

## 源码差异

可以将下列差异保存为补丁，在上述 VISE 提交上用 `git apply --check` 检查后应用。

```diff
diff --git a/core/src/hook_memory.hpp b/core/src/hook_memory.hpp
index 5a95213..cab43ca 100644
--- a/core/src/hook_memory.hpp
+++ b/core/src/hook_memory.hpp
@@ -106,6 +106,7 @@ public:
     DWORD first_skipped_tid() const noexcept { return skipped_count_ ? skipped_ids_[0] : 0u; }
 
 private:
+    bool suspend_once(bool& retryable) noexcept;
     bool suspend_one(DWORD pid, DWORD id) noexcept;
 
     struct SuspendedThread {
diff --git a/core/src/thread_suspend.cpp b/core/src/thread_suspend.cpp
index 4d0f484..05510bd 100644
--- a/core/src/thread_suspend.cpp
+++ b/core/src/thread_suspend.cpp
@@ -67,6 +67,21 @@ bool not_started(HANDLE thread) noexcept
 
 // false: a thread could not be listed or suspended; none is left suspended.
 bool OtherThreadsSuspended::suspend() noexcept
+{
+    // A Windows thread can be enumerated while it is exiting but no longer
+    // suspendable. Resume our other threads before giving it time to exit.
+    constexpr DWORD retry_delays_ms[] = {1u, 4u, 12u};
+    for (std::size_t attempt = 0;; ++attempt) {
+        bool retryable = false;
+        if (suspend_once(retryable))
+            return true;
+        if (!retryable || attempt == std::size(retry_delays_ms))
+            return false;
+        Sleep(retry_delays_ms[attempt]);
+    }
+}
+
+bool OtherThreadsSuspended::suspend_once(bool& retryable) noexcept
 {
     const DWORD pid = GetCurrentProcessId();
     const DWORD self = GetCurrentThreadId();
@@ -132,6 +147,7 @@ bool OtherThreadsSuspended::suspend() noexcept
     }
 
     resume();
+    retryable = next_thread != nullptr;
     return false;
 }
```

## VISE 原始许可证

```text
MIT License

Copyright (c) 2026 letilav0

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
