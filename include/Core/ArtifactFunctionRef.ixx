module;

#include <cstdlib>
#include <cstddef>
#include <type_traits>
#include <utility>

export module Core.ArtifactFunctionRef;

export namespace ArtifactCore {

template<typename Signature>
class ArtifactFunctionRef;

template<typename R, typename... Args>
class ArtifactFunctionRef<R(Args...)> {
public:
    ArtifactFunctionRef() noexcept = default;
    ArtifactFunctionRef(std::nullptr_t) noexcept {}

    ArtifactFunctionRef(R (*function)(Args...)) noexcept
        : storage_(reinterpret_cast<const void*>(function)),
          invoke_([](const void* storage, Args... args) -> R {
              const auto functionPtr = reinterpret_cast<R (*)(Args...)>(
                  const_cast<void*>(storage));
              return functionPtr(std::forward<Args>(args)...);
          }) {}

    template<typename F>
        requires (!std::is_same_v<std::remove_cvref_t<F>, ArtifactFunctionRef> &&
                  std::is_invocable_r_v<R, F&, Args...>)
    ArtifactFunctionRef(F& callable) noexcept
        : storage_(&callable),
          invoke_([](const void* storage, Args... args) -> R {
              return (*static_cast<F*>(const_cast<void*>(storage)))(
                  std::forward<Args>(args)...);
          }) {}

    // Binds an rvalue callable (typically a temporary lambda) for the
    // duration of the full expression that constructs this reference.
    // Synchronous invocation only: the borrowed callable dies at the end
    // of that full expression, so storing the reference is a bug. This
    // intentionally reverses the previous no-temporary contract (see
    // ArtifactFunctionRefContractTest) to support passing temporary
    // lambdas to synchronous callback parameters. Pointer callables are
    // excluded here; function pointers keep using the dedicated
    // constructor above.
    template<typename F>
        requires (!std::is_lvalue_reference_v<F> &&
                  !std::is_pointer_v<std::remove_cvref_t<F>> &&
                  !std::is_same_v<std::remove_cvref_t<F>, ArtifactFunctionRef> &&
                  std::is_invocable_r_v<R, std::remove_cvref_t<F>&, Args...>)
    ArtifactFunctionRef(F&& callable) noexcept
        : storage_(&callable),
          invoke_([](const void* storage, Args... args) -> R {
              return (*static_cast<std::remove_cvref_t<F>*>(
                  const_cast<void*>(storage)))(std::forward<Args>(args)...);
          }) {}

    [[nodiscard]] bool isValid() const noexcept { return invoke_ != nullptr; }
    explicit operator bool() const noexcept { return isValid(); }
    void clear() noexcept { storage_ = nullptr; invoke_ = nullptr; }

    R invoke(Args... args) const {
        if (!invoke_) std::abort();
        return invoke_(storage_, std::forward<Args>(args)...);
    }

    R operator()(Args... args) const {
        return invoke(std::forward<Args>(args)...);
    }

private:
    const void* storage_ = nullptr;
    R (*invoke_)(const void*, Args...) = nullptr;
};

} // namespace ArtifactCore
