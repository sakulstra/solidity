/*
	This file is part of solidity.

	solidity is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 3 of the License, or
	(at your option) any later version.

	solidity is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with solidity.  If not, see <http://www.gnu.org/licenses/>.
*/
// SPDX-License-Identifier: GPL-3.0
/**
 * Specific AST walkers that collect semantical facts.
 */

#include <libyul/optimiser/Semantics.h>

#include <libyul/optimiser/OptimizerUtilities.h>
#include <libyul/ControlFlowSideEffectsCollector.h>
#include <libyul/Exceptions.h>
#include <libyul/AST.h>
#include <libyul/Dialect.h>
#include <libyul/Utilities.h>

#include <libevmasm/SemanticInformation.h>

#include <libsolutil/Common.h>
#include <libsolutil/CommonData.h>
#include <libsolutil/Algorithms.h>

#include <limits>
#include <optional>

using namespace solidity;
using namespace solidity::util;
using namespace solidity::yul;

namespace
{

SideEffects downgradeWritesForTerminatingBlock(SideEffects _sideEffects)
{
	if (_sideEffects.memory == SideEffects::Write)
		_sideEffects.memory = SideEffects::Read;
	if (_sideEffects.storage == SideEffects::Write)
		_sideEffects.storage = SideEffects::Read;
	if (_sideEffects.transientStorage == SideEffects::Write)
		_sideEffects.transientStorage = SideEffects::Read;
	return _sideEffects;
}

class TerminatingAwareCallCollector: public ASTWalker
{
public:
	TerminatingAwareCallCollector(
		Dialect const& _dialect,
		std::map<YulName, ControlFlowSideEffects> const& _controlFlowSideEffects
	):
		m_dialect(_dialect),
		m_controlFlowSideEffects(_controlFlowSideEffects)
	{
		continuingCalls[YulName{}] = {};
		terminatingCalls[YulName{}] = {};
	}

	using ASTWalker::operator();

	void operator()(Block const& _block) override
	{
		bool const terminates =
			!m_inTerminatingContext &&
			TerminationFinder::blockUnconditionallyTerminates(m_dialect, _block, &m_controlFlowSideEffects);
		ScopedSaveAndRestore terminatingGuard(m_inTerminatingContext, m_inTerminatingContext || terminates);
		ASTWalker::operator()(_block);
	}

	void operator()(FunctionDefinition const& _functionDefinition) override
	{
		ScopedSaveAndRestore functionGuard(m_currentFunction, YulName{_functionDefinition.name});
		bool functionNeverContinues =
			m_controlFlowSideEffects.count(_functionDefinition.name) &&
			!m_controlFlowSideEffects.at(_functionDefinition.name).canContinue;
		ScopedSaveAndRestore terminatingGuard(m_inTerminatingContext, std::move(functionNeverContinues));
		continuingCalls[m_currentFunction] = {};
		terminatingCalls[m_currentFunction] = {};
		ASTWalker::operator()(_functionDefinition);
	}

	void operator()(FunctionCall const& _functionCall) override
	{
		FunctionHandle const handle = functionNameToHandle(_functionCall.functionName);
		auto& calls = m_inTerminatingContext ? terminatingCalls[m_currentFunction] : continuingCalls[m_currentFunction];
		if (!util::contains(calls, handle))
			calls.emplace_back(handle);
		ASTWalker::operator()(_functionCall);
	}

	std::map<FunctionHandle, std::vector<FunctionHandle>> continuingCalls;
	std::map<FunctionHandle, std::vector<FunctionHandle>> terminatingCalls;

private:
	Dialect const& m_dialect;
	std::map<YulName, ControlFlowSideEffects> const& m_controlFlowSideEffects;
	YulName m_currentFunction;
	bool m_inTerminatingContext = false;
};

}


SideEffectsCollector::SideEffectsCollector(
		Dialect const& _dialect,
		Expression const& _expression,
		std::map<FunctionHandle, SideEffects> const* _functionSideEffects
):
	SideEffectsCollector(_dialect, _functionSideEffects)
{
	visit(_expression);
}

SideEffectsCollector::SideEffectsCollector(Dialect const& _dialect, Statement const& _statement):
	SideEffectsCollector(_dialect)
{
	visit(_statement);
}

SideEffectsCollector::SideEffectsCollector(
	Dialect const& _dialect,
	Block const& _ast,
	std::map<FunctionHandle, SideEffects> const* _functionSideEffects,
	std::map<YulName, ControlFlowSideEffects> const* _controlFlowSideEffects
):
	SideEffectsCollector(_dialect, _functionSideEffects, _controlFlowSideEffects)
{
	operator()(_ast);
}

SideEffectsCollector::SideEffectsCollector(
	Dialect const& _dialect,
	ForLoop const& _ast,
	std::map<FunctionHandle, SideEffects> const* _functionSideEffects,
	std::map<YulName, ControlFlowSideEffects> const* _controlFlowSideEffects
):
	SideEffectsCollector(_dialect, _functionSideEffects, _controlFlowSideEffects)
{
	operator()(_ast);
}

void SideEffectsCollector::operator()(If const& _if)
{
	visit(*_if.condition);
	bool const terminates =
		!m_inTerminatingBranch &&
		TerminationFinder::blockUnconditionallyTerminates(m_dialect, _if.body, m_controlFlowSideEffects);
	ScopedSaveAndRestore guard(m_inTerminatingBranch, m_inTerminatingBranch || terminates);
	(*this)(_if.body);
}

void SideEffectsCollector::operator()(FunctionDefinition const& _functionDefinition)
{
	ScopedSaveAndRestore guard(m_inTerminatingBranch, false);
	ASTWalker::operator()(_functionDefinition);
}

void SideEffectsCollector::operator()(FunctionCall const& _functionCall)
{
	ASTWalker::operator()(_functionCall);

	SideEffects callSideEffects;
	FunctionHandle functionHandle = functionNameToHandle(_functionCall.functionName);
	if (BuiltinFunction const* builtin = resolveBuiltinFunction(_functionCall.functionName, m_dialect))
		callSideEffects = builtin->sideEffects;
	else if (m_functionSideEffects && m_functionSideEffects->count(functionHandle))
		callSideEffects = m_functionSideEffects->at(functionHandle);
	else
		callSideEffects = SideEffects::worst();

	if (m_inTerminatingBranch)
		callSideEffects = downgradeWritesForTerminatingBlock(callSideEffects);

	m_sideEffects += callSideEffects;
}

bool MSizeFinder::containsMSize(Dialect const& _dialect, Block const& _ast)
{
	MSizeFinder finder(_dialect);
	finder(_ast);
	return finder.m_msizeFound;
}

bool MSizeFinder::containsMSize(Object const& _object)
{
	yulAssert(_object.dialect());
	if (containsMSize(*_object.dialect(), _object.code()->root()))
		return true;

	for (std::shared_ptr<ObjectNode> const& node: _object.subObjects)
		if (auto const* object = dynamic_cast<Object const*>(node.get()))
			if (containsMSize(*object))
				return true;

	return false;
}

void MSizeFinder::operator()(FunctionCall const& _functionCall)
{
	ASTWalker::operator()(_functionCall);

	if (BuiltinFunction const* builtin = resolveBuiltinFunction(_functionCall.functionName, m_dialect))
		if (builtin->isMSize)
			m_msizeFound = true;
}

std::map<FunctionHandle, SideEffects> SideEffectsPropagator::sideEffects(
	Dialect const& _dialect,
	CallGraph const& _directCallGraph
)
{
	// Any loop currently makes a function non-movable, because
	// it could be a non-terminating loop.
	// The same is true for any function part of a call cycle.
	// In the future, we should refine that, because the property
	// is actually a bit different from "not movable".

	std::map<FunctionHandle, SideEffects> ret;
	for (auto const& function: _directCallGraph.functionsWithLoops)
	{
		ret[function].movable = false;
		ret[function].canBeRemoved = false;
		ret[function].canBeRemovedIfNoMSize = false;
		ret[function].cannotLoop = false;
	}

	CallGraphCycles const callCycles = _directCallGraph.analyzeCallCycles();
	for (auto const& function: callCycles.recursiveFunctions)
	{
		ret[function].movable = false;
		ret[function].canBeRemoved = false;
		ret[function].canBeRemovedIfNoMSize = false;
		ret[function].cannotLoop = false;
	}

	for (auto const& call: _directCallGraph.functionCalls)
	{
		FunctionHandle funName = call.first;
		SideEffects sideEffects;
		auto _visit = [&, visited = std::set<FunctionHandle>{}](FunctionHandle _function, auto&& _recurse) mutable {
			if (!visited.insert(_function).second)
				return;
			if (sideEffects == SideEffects::worst())
				return;
			if (BuiltinHandle const* builtinHandle = std::get_if<BuiltinHandle>(&_function))
				sideEffects += _dialect.builtin(*builtinHandle).sideEffects;
			else
			{
				if (ret.count(_function))
					sideEffects += ret[_function];
				for (FunctionHandle const& callee: _directCallGraph.functionCalls.at(_function))
					_recurse(callee, _recurse);
			}
		};
		for (auto const& _v: call.second)
			_visit(_v, _visit);
		ret[funName] += sideEffects;
	}
	return ret;
}

std::map<FunctionHandle, SideEffects> SideEffectsPropagator::sideEffectsOnContinuingPaths(
	Dialect const& _dialect,
	Block const& _ast,
	std::map<YulName, ControlFlowSideEffects> const* _controlFlowSideEffects
)
{
	CallGraph const directCallGraph = CallGraphGenerator::callGraph(_ast);
	std::optional<std::map<YulName, ControlFlowSideEffects>> ownedControlFlowSideEffects;
	if (!_controlFlowSideEffects)
	{
		ownedControlFlowSideEffects = ControlFlowSideEffectsCollector{_dialect, _ast}.functionSideEffectsNamed();
		_controlFlowSideEffects = &*ownedControlFlowSideEffects;
	}

	TerminatingAwareCallCollector callCollector(_dialect, *_controlFlowSideEffects);
	callCollector(_ast);

	std::map<FunctionHandle, SideEffects> ret;
	for (auto const& function: directCallGraph.functionsWithLoops)
	{
		ret[function].movable = false;
		ret[function].canBeRemoved = false;
		ret[function].canBeRemovedIfNoMSize = false;
		ret[function].cannotLoop = false;
	}

	CallGraphCycles const callCycles = directCallGraph.analyzeCallCycles();
	for (auto const& function: callCycles.recursiveFunctions)
	{
		ret[function].movable = false;
		ret[function].canBeRemoved = false;
		ret[function].canBeRemovedIfNoMSize = false;
		ret[function].cannotLoop = false;
	}

	for (auto const& [funName, _]: directCallGraph.functionCalls)
	{
		SideEffects sideEffects;
		auto visitCallee = [&, visited = std::set<std::pair<FunctionHandle, bool>>{}](
			FunctionHandle _function,
			bool _inTerminating,
			auto&& _recurse
		) mutable {
			if (visited.count({_function, false}))
				return;
			if (_inTerminating && visited.count({_function, true}))
				return;
			visited.insert({_function, _inTerminating});
			if (sideEffects == SideEffects::worst())
				return;
			if (BuiltinHandle const* builtinHandle = std::get_if<BuiltinHandle>(&_function))
			{
				SideEffects builtinEffects = _dialect.builtin(*builtinHandle).sideEffects;
				if (_inTerminating)
					builtinEffects = downgradeWritesForTerminatingBlock(builtinEffects);
				sideEffects += builtinEffects;
			}
			else
			{
				if (
					directCallGraph.functionsWithLoops.count(std::get<YulName>(_function)) ||
					callCycles.recursiveFunctions.count(_function)
				)
				{
					sideEffects.movable = false;
					sideEffects.canBeRemoved = false;
					sideEffects.canBeRemovedIfNoMSize = false;
					sideEffects.cannotLoop = false;
				}
				for (FunctionHandle const& callee: callCollector.continuingCalls[_function])
					_recurse(callee, _inTerminating, _recurse);
				for (FunctionHandle const& callee: callCollector.terminatingCalls[_function])
					_recurse(callee, true, _recurse);
			}
		};
		for (FunctionHandle const& callee: callCollector.continuingCalls[funName])
			visitCallee(callee, false, visitCallee);
		for (FunctionHandle const& callee: callCollector.terminatingCalls[funName])
			visitCallee(callee, true, visitCallee);
		ret[funName] += sideEffects;
	}
	return ret;
}

MovableChecker::MovableChecker(Dialect const& _dialect, Expression const& _expression):
	MovableChecker(_dialect)
{
	visit(_expression);
}

void MovableChecker::operator()(Identifier const& _identifier)
{
	SideEffectsCollector::operator()(_identifier);
	m_variableReferences.emplace(_identifier.name);
}

void MovableChecker::visit(Statement const&)
{
	assertThrow(false, OptimizerException, "Movability for statement requested.");
}

std::pair<TerminationFinder::ControlFlow, size_t> TerminationFinder::firstUnconditionalControlFlowChange(
	std::vector<Statement> const& _statements
)
{
	for (size_t i = 0; i < _statements.size(); ++i)
	{
		ControlFlow controlFlow = controlFlowKind(_statements[i]);
		if (controlFlow != ControlFlow::FlowOut)
			return {controlFlow, i};
	}
	return {ControlFlow::FlowOut, std::numeric_limits<size_t>::max()};
}

TerminationFinder::ControlFlow TerminationFinder::controlFlowKind(Statement const& _statement)
{
	if (
		std::holds_alternative<VariableDeclaration>(_statement) &&
		std::get<VariableDeclaration>(_statement).value &&
		containsNonContinuingFunctionCall(*std::get<VariableDeclaration>(_statement).value)
	)
		return ControlFlow::Terminate;
	else if (
		std::holds_alternative<Assignment>(_statement) &&
		containsNonContinuingFunctionCall(*std::get<Assignment>(_statement).value)
	)
		return ControlFlow::Terminate;
	else if (
		std::holds_alternative<ExpressionStatement>(_statement) &&
		containsNonContinuingFunctionCall(std::get<ExpressionStatement>(_statement).expression)
	)
		return ControlFlow::Terminate;
	else if (std::holds_alternative<Break>(_statement))
		return ControlFlow::Break;
	else if (std::holds_alternative<Continue>(_statement))
		return ControlFlow::Continue;
	else if (std::holds_alternative<Leave>(_statement))
		return ControlFlow::Leave;
	else
		return ControlFlow::FlowOut;
}

bool TerminationFinder::containsNonContinuingFunctionCall(Expression const& _expr)
{
	if (auto functionCall = std::get_if<FunctionCall>(&_expr))
	{
		for (auto const& arg: functionCall->arguments)
			if (containsNonContinuingFunctionCall(arg))
				return true;

		if (BuiltinFunction const* builtin = resolveBuiltinFunction(functionCall->functionName, m_dialect))
			return !builtin->controlFlowSideEffects.canContinue;

		yulAssert(std::holds_alternative<Identifier>(functionCall->functionName));
		auto const& name = std::get<Identifier>(functionCall->functionName).name;
		if (m_functionSideEffects && m_functionSideEffects->count(name))
			return !m_functionSideEffects->at(name).canContinue;
	}
	return false;
}

bool TerminationFinder::blockUnconditionallyTerminates(
	Dialect const& _dialect,
	Block const& _block,
	std::map<YulName, ControlFlowSideEffects> const* _functionSideEffects
)
{
	struct EscapeFinder: public ASTWalker
	{
		bool found = false;
		size_t loopDepth = 0;

		using ASTWalker::operator();
		void operator()(Break const&) override
		{
			if (loopDepth == 0)
				found = true;
		}
		void operator()(Continue const&) override
		{
			if (loopDepth == 0)
				found = true;
		}
		void operator()(Leave const&) override { found = true; }
		void operator()(ForLoop const& _forLoop) override
		{
			(*this)(_forLoop.pre);
			visit(*_forLoop.condition);
			++loopDepth;
			(*this)(_forLoop.body);
			(*this)(_forLoop.post);
			--loopDepth;
		}
		void operator()(FunctionDefinition const&) override {}
	};

	TerminationFinder terminationFinder(_dialect, _functionSideEffects);
	EscapeFinder escapeFinder;
	for (Statement const& statement: _block.statements)
	{
		ControlFlow const controlFlow = terminationFinder.controlFlowKind(statement);
		if (controlFlow == ControlFlow::Terminate)
			return true;
		if (controlFlow != ControlFlow::FlowOut)
			return false;
		if (Block const* nestedBlock = std::get_if<Block>(&statement))
			if (blockUnconditionallyTerminates(_dialect, *nestedBlock, _functionSideEffects))
				return true;
		escapeFinder.visit(statement);
		if (escapeFinder.found)
			return false;
	}
	return false;
}
