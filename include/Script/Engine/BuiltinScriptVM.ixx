module;
#include <string>
export module Script.Engine.BuiltinVM;

import Memory.SharedPtr;

import Script.Expression.Value;
import Script.Expression.Evaluator;
import Script.Expression.Parser;
import Script.Engine.Context;

export namespace ArtifactCore {
 
 class BuiltinScriptVM
 {
 private:
  class Impl;
  Impl* impl_;
	
 public:
  BuiltinScriptVM();
  ~BuiltinScriptVM();
  
  // Evaluate expression
  ExpressionValue evaluate(const std::string& expression);
  // Evaluate a parsed AST directly (caller may use ScriptContext to parse/cache AST)
  ExpressionValue evaluateAST(const SharedPtr<ExprNode>& ast);
  
  // Evaluate with ScriptContext and optional timeout (ms). timeoutMs <= 0 means no timeout.
  ExpressionValue evaluate(const std::string& expression, ScriptContext& context, int timeoutMs = 0);
  
  // Variable management
  void setVariable(const std::string& name, const ExpressionValue& value);
  ExpressionValue getVariable(const std::string& name) const;
  
  // Error handling
  std::string getError() const;
  bool hasError() const;
 };

 typedef SharedPtr<BuiltinScriptVM> BuiltinScriptVMPtr;
 typedef WeakPtr<BuiltinScriptVM>	  BuiltinScriptVMWeakPtr;

};
