# DefenseGame C++ 서버

이 디렉터리에는 **게임에 속하는 C++ 코드**만 둔다. 사용자 ID별 Actor 메일박스를 선택하는 `PlayerActorRegistry`가 첫 구성 요소다. 범용 메일박스·Worker·취소 구현은 별도 공개 저장소 [CppActorCore](https://github.com/jeongmin06/CppActorCore)에 있으며, `CMakeLists.txt`가 특정 커밋에 고정해 가져온다.

현재 C++ HTTP·인증·진행도·편성·스킬·JSON 저장은 구현되지 않았다. Godot 개발 실행기는 기존 C# 서버를 사용한다.

## 빌드와 테스트

CMake 명령줄 도구가 설치된 환경에서 저장소 루트 기준:

```sh
cmake -S server/cpp -B /tmp/defensegame-cpp/build
cmake --build /tmp/defensegame-cpp/build
ctest --test-dir /tmp/defensegame-cpp/build --output-on-failure
```

로컬에서 CppActorCore를 함께 수정할 때는 클론 경로를 명시한다. 이 설정은 CMake가 GitHub에서 코어를 내려받지 않고 해당 로컬 소스를 사용한다.

```sh
cmake -S server/cpp -B /tmp/defensegame-cpp/build \
  -DCPP_ACTOR_CORE_SOURCE_DIR=/absolute/path/to/CppActorCore
```

이 PC에는 Apple Clang과 Xcode Command Line Tools가 있어 C++ 컴파일은 가능하다. CMake는 별도 설치가 필요하며 IDE의 CMake 확장 프로그램은 선택 사항이다.
