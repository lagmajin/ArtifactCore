module;
#include <functional>
#include <unordered_map>
class tst_QList;
#include <QVariant>
#include <QString>
#include <QVector>

export module Script.Builtin.Manager;

export namespace ArtifactCore {

 using Value = QVariant; // Ȉ Value ^
 using BuiltinFunc = std::function<Value(const QVector<Value>&)>;

 class BuiltinManager {
 private:
  std::unordered_map<QString, BuiltinFunc> funcs;
 public:
  // ֐o^
  void registerFunction(const QString& name, BuiltinFunc func);

  // ֐폜
  void removeFunction(const QString& name);

  // ֐Ăяo
  Value callFunction(const QString& name, const QVector<Value>& args);

  // o^ς݊֐̈ꗗ擾ifobOpj
  QVector<QString> listFunctions() const;


 };



};
