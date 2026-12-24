# C++ Actor 서버 전환

현재 이 디렉터리는 **1단계 Actor 런타임과 테스트**다. HTTP·인증·게임 규칙·JSON 저장은 아직 C# 서버에 있으며 C++ 실행 서버로 전환되지 않았다.

## macOS에서 빌드

Apple Clang과 Xcode Command Line Tools만 있으면 다음 명령으로 Actor 테스트를 빌드할 수 있다.

```sh
mkdir -p /tmp/defensegame-cpp
clang++ -std=c++20 -Wall -Wextra -Wpedantic -pthread \
  -I server/cpp/include \
  server/cpp/src/actor_runtime.cpp server/cpp/tests/actor_runtime_tests.cpp \
  -o /tmp/defensegame-cpp/actor_runtime_tests
/tmp/defensegame-cpp/actor_runtime_tests
```

CMake를 설치한 경우에는 다음을 사용할 수 있다.

```sh
cmake -S server/cpp -B /tmp/defensegame-cpp/build
cmake --build /tmp/defensegame-cpp/build
ctest --test-dir /tmp/defensegame-cpp/build --output-on-failure
```

에디터의 CMake 확장 프로그램은 선택 사항이다. 빌드 자체에는 CMake 명령줄 도구만 필요하다.

## 핵심 계약

`ActorRuntime`이 Worker와 스케줄러를 소유한다. `create_actor()`로 사용자별 메일박스를 만들고 `ask()`로 액션을 제출하면 `std::future`가 결과를 돌려준다. 같은 Actor는 FIFO로 한 메시지씩 실행한다. 요청이나 런타임이 취소되면 future가 `ActorCancelled`로 완료된다. 실행 중 액션은 실제 반환할 때까지 같은 Actor의 다음 액션을 막는다.

액션은 `CancellationToken`을 확인해야 한다. 긴 파일·네트워크 I/O를 액션에서 동기적으로 실행하지 않는다. 현재 구현은 C++ 전환의 동시성 기반이며 전체 게임 서버가 아니다.
